#include "driver.h"
#include "fault.h"
#define DRIVER_MAX 32
#define DEVICE_MAX 256

typedef struct { const pci_driver_t *driver; const pci_device_t *device; driver_state_t state; int result; } binding_t;
static const pci_driver_t *drivers[DRIVER_MAX];
static size_t driver_count;
static binding_t bindings[DEVICE_MAX];
static size_t binding_count;
static uint64_t kernel_hhdm;

void driver_init(uint64_t hhdm) { driver_count=0; binding_count=0; kernel_hhdm=hhdm; }
int driver_register_pci(const pci_driver_t *d) {
    if (!d || !d->name || !d->probe || driver_count>=DRIVER_MAX) return -1;
    for (size_t i=0;i<driver_count;i++) if (drivers[i]==d) return -2;
    drivers[driver_count++]=d; return 0;
}
void driver_probe_all(void) {
    size_t n=pci_device_count();
    for (size_t i=0;i<n && binding_count<DEVICE_MAX;i++) {
        const pci_device_t *dev=pci_device_get(i); if (!dev) continue;
        for (size_t j=0;j<driver_count;j++) {
            const pci_driver_t *d=drivers[j];
            if ((d->vendor_id!=0xFFFF && d->vendor_id!=dev->vendor_id) ||
                (d->device_id!=0xFFFF && d->device_id!=dev->device_id)) continue;
            binding_t *b=&bindings[binding_count++];
            b->driver=d; b->device=dev; b->state=DRIVER_PROBING; b->result=-99;
            /* Driver probes must use finite polling timeouts and never wait for IRQs. */
            b->result=d->probe(dev,kernel_hhdm);
            b->state=(b->result==0)?DRIVER_BOUND:
                     (b->result>0)?DRIVER_DETECTED:DRIVER_FAILED;
            if (b->state == DRIVER_FAILED) {
                fault_report(FAULT_HARDWARE, FAULT_ERROR, d->name,
                             "device probe failed; driver left unbound", b->result);
            }
        }
    }
}
size_t driver_bound_count(void) { size_t n=0; for(size_t i=0;i<binding_count;i++) if(bindings[i].state==DRIVER_BOUND)n++; return n; }
size_t driver_detected_count(void) { size_t n=0; for(size_t i=0;i<binding_count;i++) if(bindings[i].state==DRIVER_DETECTED)n++; return n; }
size_t driver_failed_count(void) { size_t n=0; for(size_t i=0;i<binding_count;i++) if(bindings[i].state==DRIVER_FAILED)n++; return n; }
const char *driver_state_name(driver_state_t s) { return s==DRIVER_BOUND?"bound":s==DRIVER_DETECTED?"detected/inactive":s==DRIVER_FAILED?"failed":s==DRIVER_PROBING?"probing":"unbound"; }
