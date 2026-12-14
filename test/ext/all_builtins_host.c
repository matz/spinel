/* A pure-C host that runs the init of a kernel compiled with
   --ext-class all: the init prints. */
void Init_ext_all_builtins(void);

int main(void) {
  Init_ext_all_builtins();
  return 0;
}
