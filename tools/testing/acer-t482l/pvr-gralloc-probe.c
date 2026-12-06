/* Route only this test process to the stock Android 10 gralloc HAL. */
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern char *dlerror(void);
extern int strcmp(const char *, const char *);
extern unsigned long strlen(const char *);
extern long write(int, const void *, unsigned long);

int hw_get_module(const char *id, const void **module)
{
    if (!strcmp(id, "gralloc")) {
        void *library = dlopen("/data/local/tmp/pvr-vndk29/gralloc.mt6761.so", 2);
        if (library) {
            *module = dlsym(library, "HMI");
            if (*module)
                return 0;
        }
        const char *error = dlerror();
        if (error) {
            write(2, error, strlen(error));
            write(2, "\n", 1);
        }
        return -2;
    }
    void *hardware = dlopen("libhardware.so", 2);
    if (!hardware)
        return -2;
    int (*lookup)(const char *, const void **) = dlsym(hardware, "hw_get_module");
    return lookup ? lookup(id, module) : -2;
}
