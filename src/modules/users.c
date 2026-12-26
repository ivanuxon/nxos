#include "users.h"
#include "../kernel/klib.h"
#include <stddef.h>
#include <stdint.h>

static user_t user_table[MAX_USERS];
static uint32_t current_uid;
static uint32_t uid_stack[8];
static unsigned uid_stack_depth;
static uint32_t salt_counter;

static void secure_zero(void *ptr, size_t n) {
    volatile uint8_t *p = (volatile uint8_t *)ptr;
    while (n--) *p++ = 0;
}

static const uint32_t sha_k[64] = {
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
  0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
  0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
  0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};

typedef struct {
    uint32_t h[8];
    uint64_t bits;
    uint8_t block[64];
    size_t used;
} sha256_ctx;

static uint32_t rr(uint32_t x, unsigned n) { return (x >> n) | (x << (32 - n)); }

static void sha_transform(sha256_ctx *c, const uint8_t *p) {
    uint32_t w[64], a,b,d,e,f,g,h,t1,t2,cc;
    for (int i=0;i<16;i++) w[i]=((uint32_t)p[i*4]<<24)|((uint32_t)p[i*4+1]<<16)|((uint32_t)p[i*4+2]<<8)|p[i*4+3];
    for (int i=16;i<64;i++) {
        uint32_t s0=rr(w[i-15],7)^rr(w[i-15],18)^(w[i-15]>>3);
        uint32_t s1=rr(w[i-2],17)^rr(w[i-2],19)^(w[i-2]>>10);
        w[i]=w[i-16]+s0+w[i-7]+s1;
    }
    a=c->h[0]; b=c->h[1]; cc=c->h[2]; d=c->h[3]; e=c->h[4]; f=c->h[5]; g=c->h[6]; h=c->h[7];
    for(int i=0;i<64;i++) {
        uint32_t s1=rr(e,6)^rr(e,11)^rr(e,25);
        uint32_t ch=(e&f)^(~e&g);
        t1=h+s1+ch+sha_k[i]+w[i];
        uint32_t s0=rr(a,2)^rr(a,13)^rr(a,22);
        uint32_t maj=(a&b)^(a&cc)^(b&cc);
        t2=s0+maj;
        h=g; g=f; f=e; e=d+t1; d=cc; cc=b; b=a; a=t1+t2;
    }
    c->h[0]+=a;c->h[1]+=b;c->h[2]+=cc;c->h[3]+=d;
    c->h[4]+=e;c->h[5]+=f;c->h[6]+=g;c->h[7]+=h;
}

static void sha_init(sha256_ctx *c) {
    static const uint32_t init[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    memcpy(c->h,init,sizeof(init)); c->bits=0; c->used=0;
}
static void sha_update(sha256_ctx *c,const void *data,size_t n) {
    const uint8_t *p=(const uint8_t*)data;
    c->bits+=(uint64_t)n*8;
    while(n) {
        size_t take=64-c->used; if(take>n) take=n;
        memcpy(c->block+c->used,p,take); c->used+=take; p+=take; n-=take;
        if(c->used==64){sha_transform(c,c->block);c->used=0;}
    }
}
static void sha_final(sha256_ctx *c,uint8_t out[32]) {
    uint64_t bits=c->bits;
    c->block[c->used++]=0x80;
    if(c->used>56){while(c->used<64)c->block[c->used++]=0;sha_transform(c,c->block);c->used=0;}
    while(c->used<56)c->block[c->used++]=0;
    for(int i=7;i>=0;i--)c->block[c->used++]=(uint8_t)(bits>>(i*8));
    sha_transform(c,c->block);
    for(int i=0;i<8;i++){out[i*4]=(uint8_t)(c->h[i]>>24);out[i*4+1]=(uint8_t)(c->h[i]>>16);out[i*4+2]=(uint8_t)(c->h[i]>>8);out[i*4+3]=(uint8_t)c->h[i];}
}

static int cpu_has_rdrand(void) {
    uint32_t eax, ebx, ecx, edx;
#if defined(__x86_64__)
    uint64_t before, after;
    __asm__ volatile("pushfq; popq %0" : "=r"(before));
    uint64_t toggled = before ^ (1ull << 21);
    __asm__ volatile("pushq %0; popfq" : : "r"(toggled) : "cc");
    __asm__ volatile("pushfq; popq %0" : "=r"(after));
    __asm__ volatile("pushq %0; popfq" : : "r"(before) : "cc");
#else
    uint32_t before, after;
    __asm__ volatile("pushfl; popl %0" : "=r"(before));
    uint32_t toggled = before ^ (1u << 21);
    __asm__ volatile("pushl %0; popfl" : : "r"(toggled) : "cc");
    __asm__ volatile("pushfl; popl %0" : "=r"(after));
    __asm__ volatile("pushl %0; popfl" : : "r"(before) : "cc");
#endif
    if (((before ^ after) & (1u << 21)) == 0) return 0;
    eax = 1;
    __asm__ volatile("cpuid" : "+a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx));
    return (ecx & (1u << 30)) != 0;
}

static int rdrand32(uint32_t *value) {
    unsigned char ok;
    for (unsigned attempt = 0; attempt < 10; ++attempt) {
        __asm__ volatile(".byte 0x0f, 0xc7, 0xf0; setc %1"
                         : "=a"(*value), "=qm"(ok) : : "cc");
        if (ok) return 1;
    }
    return 0;
}

static void make_salt(uint8_t salt[USER_PASSWORD_SALT_SIZE]) {
    uint32_t words[4];
    uint32_t count = ++salt_counter;
    int strong = cpu_has_rdrand();
    if (strong) {
        for (int i = 0; i < 4; ++i) {
            if (!rdrand32(&words[i])) { strong = 0; break; }
        }
    }
    if (!strong) {
        /* Best-effort fallback only: not cryptographically unpredictable. */
        uint32_t lo = 0, hi = 0;
#if defined(__x86_64__)
        __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
#elif defined(__i386__)
        uint8_t a = 0, b = 0;
        __asm__ volatile("inb $0x40, %0" : "=a"(a));
        __asm__ volatile("inb $0x40, %0" : "=a"(b));
        lo = ((uint32_t)b << 8) | a;
        hi = count ^ (uint32_t)(uintptr_t)&salt_counter;
#endif
        words[0] = lo;
        words[1] = hi;
        words[2] = count;
        words[3] = (uint32_t)(uintptr_t)&user_table ^ (lo << 7) ^ (hi >> 3);
    }
    for (int i = 0; i < 4; ++i) {
        salt[i*4] = (uint8_t)words[i];
        salt[i*4+1] = (uint8_t)(words[i] >> 8);
        salt[i*4+2] = (uint8_t)(words[i] >> 16);
        salt[i*4+3] = (uint8_t)(words[i] >> 24);
    }
    secure_zero(words, sizeof(words));
}

static void password_digest(const uint8_t salt[16],const char *password,uint8_t out[32]) {
    uint8_t tmp[32], round[4];
    sha256_ctx c;
    sha_init(&c); sha_update(&c,salt,16); sha_update(&c,password,strlen(password)); sha_final(&c,tmp);
    /* Iterated salted SHA-256; a temporary bring-up KDF, not a production password store. */
    for(uint32_t i=0;i<4096;i++){
        round[0]=(uint8_t)i;round[1]=(uint8_t)(i>>8);round[2]=(uint8_t)(i>>16);round[3]=(uint8_t)(i>>24);
        sha_init(&c);sha_update(&c,salt,16);sha_update(&c,round,4);sha_update(&c,tmp,32);sha_final(&c,tmp);
    }
    memcpy(out,tmp,32);
    secure_zero(tmp,sizeof(tmp));
    secure_zero(round,sizeof(round));
    secure_zero(&c,sizeof(c));
}

static int constant_equal(const uint8_t *a,const uint8_t *b,size_t n) {
    uint8_t diff=0; for(size_t i=0;i<n;i++) diff|=a[i]^b[i]; return diff==0;
}

void users_init(void) {
    memset(user_table,0,sizeof(user_table));
    current_uid=0; uid_stack_depth=0; salt_counter=0;
    user_add("root",0,0,"/Users/root");
    user_table[0].capabilities=USER_CAP_ALL;
    user_add("user",1000,1000,"/Users/user");
    /* Start in an unprivileged shell; root access requires password-authenticated sudo/su. */
    current_uid=1000;
}

static int valid_username(const char *name) {
    size_t n;
    if (!name || !name[0]) return 0;
    n = strlen(name);
    if (n >= MAX_USERNAME || name[0] == '-') return 0;
    for (size_t i = 0; i < n; ++i) {
        char c = name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'))
            return 0;
    }
    return 1;
}

int user_add(const char *name,uint32_t uid,uint32_t gid,const char *home) {
    if (!valid_username(name) || !home || !home[0] ||
        strlen(home) >= MAX_HOME_PATH || uid == 0xFFFFFFFFu)
        return -1;
    if(user_get_by_uid(uid)||user_get_by_name(name))return -2;
    for(int i=0;i<MAX_USERS;i++)if(!user_table[i].active){
        user_t *u=&user_table[i];memset(u,0,sizeof(*u));
        u->uid=uid;u->gid=gid;strncpy(u->name,name,MAX_USERNAME-1);strncpy(u->home,home,MAX_HOME_PATH-1);
        u->capabilities=USER_CAP_DEFAULT;u->active=1;return 0;
    }
    return -3;
}
user_t *user_get_by_uid(uint32_t uid){for(int i=0;i<MAX_USERS;i++)if(user_table[i].active&&user_table[i].uid==uid)return &user_table[i];return NULL;}
user_t *user_get_by_name(const char *name){if(!name)return NULL;for(int i=0;i<MAX_USERS;i++)if(user_table[i].active&&strcmp(user_table[i].name,name)==0)return &user_table[i];return NULL;}
user_t *user_get_at(unsigned index){unsigned seen=0;for(int i=0;i<MAX_USERS;i++)if(user_table[i].active){if(seen==index)return &user_table[i];seen++;}return NULL;}

int user_set_password(uint32_t uid,const char *password) {
    user_t *u=user_get_by_uid(uid);
    size_t password_len;
    if (!u || !password) return -1;
    password_len = strlen(password);
    if (password_len < 4 || password_len >= 96) return -1;
    secure_zero(u->password_salt, sizeof(u->password_salt));
    secure_zero(u->password_hash, sizeof(u->password_hash));
    make_salt(u->password_salt);
    password_digest(u->password_salt,password,u->password_hash);
    u->password_set=1;
    return 0;
}
int user_authenticate(uint32_t uid,const char *password) {
    user_t *u=user_get_by_uid(uid);uint8_t digest[32];
    if(!u||!password)return -1;
    /* First-boot policy: accounts without a password authenticate automatically. */
    if(!u->password_set)return 0;
    password_digest(u->password_salt,password,digest);int ok=constant_equal(digest,u->password_hash,32);secure_zero(digest,sizeof(digest));return ok?0:-1;
}
int user_switch(uint32_t uid) {
    user_t *u=user_get_by_uid(uid);if(!u)return -1;
    if(current_uid!=0 && uid!=current_uid)return -2;
    current_uid=uid;return 0;
}
int user_switch_authenticated(uint32_t uid,const char *password) {
    if (!user_get_by_uid(uid)) return -1;
    if (user_authenticate(uid,password)!=0) return -1;
    /* Account switching is a login-session replacement, never a nested shell. */
    secure_zero(uid_stack, sizeof(uid_stack));
    uid_stack_depth = 0;
    current_uid = uid;
    return 0;
}
int user_exit(void){
    if (!user_is_logged_in()) return -1;
    /* The active session is destroyed. There is no implicit return account. */
    secure_zero(uid_stack, sizeof(uid_stack));
    uid_stack_depth = 0;
    current_uid = 0xFFFFFFFFu;
    return 0;
}
int user_is_logged_in(void){return current_uid!=0xFFFFFFFFu && user_get_by_uid(current_uid)!=NULL;}
uint32_t user_current_uid(void){return current_uid;}
int user_is_root(void){return current_uid==0;}
int user_has_cap(uint32_t uid,uint32_t cap){
    user_t*u=user_get_by_uid(uid);
    /* Until a password is configured, first-boot mode is intentionally permissive. */
    return u&&(uid==0||!u->password_set||(u->capabilities&cap)==cap);
}
int user_set_capabilities(uint32_t uid,uint32_t caps){user_t*u=user_get_by_uid(uid);if(!u||uid==0)return -1;u->capabilities=caps;return 0;}
uint32_t user_get_capabilities(uint32_t uid){user_t*u=user_get_by_uid(uid);return u?u->capabilities:0;}
uint32_t user_sudo_enter(const char *password){uint32_t old=current_uid;if(current_uid==0)return 0;if(user_authenticate(current_uid,password)!=0)return 0xFFFFFFFFu;current_uid=0;return old;}
void user_restore_uid(uint32_t uid){if (uid != 0xFFFFFFFFu && user_get_by_uid(uid)) current_uid=uid;}
