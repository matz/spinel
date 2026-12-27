# Kernel's functions that CRuby declares with a rest but that take few
# arguments (exit, exit!, abort, sleep, putc) refuse any other count with an
# ArgumentError, after the operands ran: exit(1, 2) ended the program.
def t(n)
  r = yield
  puts "#{n}: #{r.inspect}"
rescue ArgumentError => e
  puts "#{n}: #{e.message}"
rescue SystemExit => e
  puts "#{n}: exit #{e.status}"
end

t("exit") { exit(1, 2) }
t("exit in a value") { x = exit(1, 2); x }
t("exit as a statement") { exit(1, 2); 1 }
t("exit with three") { exit(true, 2, 3) }
t("abort") { abort("a", "b") }
t("abort as a statement") { abort("a", "b"); 1 }
t("exit!") { exit!(1, 2) }
t("exit! as a statement") { exit!(1, 2); 1 }
t("sleep") { sleep(0, 1) }
t("sleep as a statement") { sleep(0, 1); 1 }
t("putc") { putc("a", "b") }
t("putc with none") { putc }
t("srand as a statement") { srand(1, 2); 1 }
t("Kernel.exit") { Kernel.exit(1, 2) }
t("Kernel.abort") { Kernel.abort("a", "b"); 1 }
t("operands first") { exit(puts("one"), puts("two")) }
t("splat") { a = [1, 2]; exit(*a) }
t("status") { exit(3) }
t("no status") { exit }
t("false") { exit(false) }
t("slept") { sleep(0) }
