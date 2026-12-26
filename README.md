# NextOS

Единая кодовая база, объединяющая старый 32-битный Garmony и актуальный 64-битный NextOS.
Рабочее имя ядра — **GarmonyKernel**. Система остаётся headless: терминал/CLI, без GUI.

## Архитектуры

| Цель | Загрузчик | Результат | Статус |
|---|---|---|---|
| x86_64 | Limine, BIOS + UEFI x64 | `build/nextos-x86_64.elf`, ISO | Основная ветка NextOS |
| i386 | GRUB Multiboot, BIOS | `build/i386/nextos-i386.elf`, ISO | Перенесённая 32-битная ветка |

Это две отдельные архитектурные сборки, а не один бинарник, который меняет разрядность.
Общий код уже используется для User Manager и базовых функций памяти/строк. Драйверы и
низкоуровневый старт пока архитектурно разделены. 32-битный путь на этом этапе BIOS-only;
UEFI32 не заявлен.

## 32-bit приложения на 64-bit ядре (compatibility layer)

Основной режим системы — **GarmonyKernel64**. На x86-64 CPU long mode включает IA-32
compatibility mode, поэтому 32-битный код в перспективе может исполняться как отдельный
32-битный userspace-процесс, не загружая второе ядро и не перезагружая систему.

В этой ревизии добавлена только подготовительная часть:

- проверка CPUID на поддержку long mode / IA-32 compatibility;
- Limine module request и загрузка тестового `ELF32 i386` модуля из ISO;
- проверка ELF32 заголовка, таблицы program headers, PT_LOAD сегментов и точки входа;
- команда `compat32` для просмотра возможностей CPU и результатов проверки модулей;
- тестовый i386 ELF в `tests/apps/probe32.S`.

**32-битные приложения пока НЕ запускаются.** ELF32 модуль только загружается загрузчиком и
проверяется ядром. Для реального запуска ещё нужны GDT с 32-bit user code/data descriptors,
TSS и корректный переход в ring 3 compatibility mode, IDT/исключения, отдельные user page
 tables/address spaces, переключение контекста и syscall ABI (например, `int 0x80`). До
реализации этих частей нельзя считать compatibility layer готовым или безопасным.

## Сборка

Зависимости для x86_64 ISO: `gcc`, `binutils`, `python3`, `xorriso`.
Зависимости для i386 ISO: дополнительно `grub-mkrescue` и GRUB BIOS modules.

```sh
# Собрать ELF-ядро x86_64
make x86_64

# Собрать ELF-ядро i386
make i386

# Собрать оба ELF
make all-arch

# Гибридный BIOS + UEFI x86_64 ISO (Limine уже лежит в boot/)
make iso

# BIOS-only x86_64 ISO
make bios-iso

# BIOS i386 ISO (GRUB Multiboot)
make i386-iso

# Оба ISO
make all-iso

# Запуск в QEMU
make run
make run-i386

# Очистка
make clean
```

`make` по умолчанию сохраняет привычное поведение и собирает x86_64 hybrid ISO.
`make all-arch` собирает оба ядра без требования к `xorriso`/`grub-mkrescue`.

## User Manager (`usrmng`)

В обеих архитектурных сборках используется общий `src/modules/users.c`.

- Учётные записи: `root` (UID 0) и `user` (UID 1000) создаются при старте.
- Shell запускается от `user`, а не от root.
- Пароли вводятся скрыто (`*`) и хранятся в виде salted/iterated SHA-256 digest в RAM.
- Для соли используется RDRAND, если CPU его поддерживает; иначе применяется слабый fallback на таймер/счётчик, который не считается криптографической энтропией.
- Логины ограничены 31 символом и ASCII-буквами/цифрами/`_`/`-`/`.`; UID `0xFFFFFFFF` зарезервирован для состояния logout. Пароль ограничен 4–95 символами.
- `sudo <command>` проверяет пароль текущего пользователя и временно выполняет команду с UID 0.
- `su <user>` проверяет пароль целевой учётной записи.
- `usrmng` позволяет менять пароли, добавлять пользователей и выдавать/отзывать capabilities.

Первоначальная настройка после каждой загрузки:

```text
usrmng passwd
sudo usrmng passwd root
usrmng list
```

Команды User Manager:

```text
usrmng list
usrmng passwd [user]
usrmng add <name> <uid>
usrmng grant <user> <capability>
usrmng revoke <user> <capability>
su <user>
sudo <command>
exit
```

Capabilities:

| Capability | Что разрешает |
|---|---|
| `users` | управление учётными записями, системные policy-команды |
| `packages` | установку NAPI-пакетов |
| `files` | создание/изменение/удаление файлов и каталогов |
| `network` | просмотр сетевой диагностики |
| `sysinfo` | PCI/framebuffer диагностику |
| `power` | команды выключения/перезагрузки в i386 shell |

Пример:

```text
sudo usrmng add tester 1001
sudo usrmng grant tester packages
sudo usrmng revoke tester files
```

## Важные ограничения безопасности

Это **первый рабочий слой управления учётными записями, а не законченная Unix-модель безопасности**.

- VFS пока RAM-only: пароли, пользователи и права сбрасываются при перезагрузке.
- В ядре пока нет полноценного userspace, процессов, переключения привилегий CPU ring 3/ring 0 и изоляции адресных пространств.
- Поэтому capabilities сейчас ограничивают команды оболочки, но не являются защитной границей от произвольного кода ядра.
- KDF — временная freestanding-реализация для bring-up, не сертифицированное хранилище паролей. RDRAND используется только при наличии поддержки CPU; fallback не является криптографически стойким источником энтропии. Нет политики блокировки после неудачных попыток и персистентной базы.
- Не использовать текущую реализацию для защиты реальных данных.

Следующие обязательные этапы для настоящей безопасности: постоянное хранилище NXFS-учётных записей в `/System/Config`, аппаратный источник энтропии, PBKDF2/Argon2id, ring 3, syscall ABI, отдельные address spaces, ACL для VFS и аудит привилегированных действий.

## Сетевой статус

RTL8168 пока только проходит начальную инициализацию/диагностику. Полноценные DMA TX/RX,
ARP, IPv4, DHCP, DNS, TCP/UDP и HTTP ещё не реализованы. Наличие `eth0` или `link=up`
не означает, что Интернет работает.

## Сборочные проверки этой ревизии

Проверено в среде разработки:

- `make x86_64` — успешно, получен ELF64 x86-64.
- `make i386` — успешно, получен ELF32 Intel 80386.
- Проверен входной ELF-класс и архитектура обоих бинарников.
- Отдельный host-тест User Manager проверил установку пароля, правильный/неправильный пароль,
  временное повышение до root и возврат к исходному UID.

ISO и реальная загрузка на железе в этой среде не проверялись: здесь нет `xorriso`,
`grub-mkrescue` и QEMU. Не считать эту ревизию подтверждённой загрузкой на ПК.

## GarmonyKernel Fault Classification

The kernel classifies reported failures into three categories:

- `HARDWARE FAULT`: a device or hardware-facing driver operation failed. The affected device should be left unbound or disabled when safe; unrelated subsystems may continue.
- `SYSTEM FAULT`: an internal kernel or subsystem invariant failed. Recoverable cases may be logged; unrecoverable CPU exceptions enter `GARMONYKERNEL PANIC` and halt.
- `USER FAULT`: invalid shell input or a rejected user operation. The shell reports the issue and continues.

The initial implementation is a reporting and policy foundation, not full fault containment. Drivers still execute in kernel space, and a faulty driver can still corrupt kernel memory or trigger a system panic.
