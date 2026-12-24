/* Sanitizer builds only. Mesa keeps memory for the whole run behind its own globals; once the
 * Vulkan loader unloads the driver, the leak checker can no longer see those globals and reports
 * that memory as lost. Staying loaded keeps the report about our own code, with nothing suppressed. */
int dlclose(void* library);
int dlclose(void* library) { (void)library; return 0; }
