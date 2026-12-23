# the Binding of a Proc or of a method reads and writes the match data of
# that scope, not of the caller
def t(name)
  print name, ": "
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

def cap; "home" =~ /(home)/; -> { $1 }; end
def mb; "meth" =~ /(meth)/; binding; end
def nob; binding; end
def late; pr = -> { $1 }; "late" =~ /(late)/; pr; end
t("proc read") { pr = cap; "caller" =~ /(caller)/; [pr.call, pr.binding.eval("$1"), eval("$1", pr.binding), $1, pr.binding.eval("$~ && $~[0]")] }
t("proc set") { pr = cap; "caller" =~ /(caller)/; pr.binding.eval("'zed' =~ /(z)/"); [$1, pr.call, pr.binding.eval("$1")] }
t("kb read") { b = mb; "caller" =~ /(caller)/; [b.eval("$1"), eval("$1", b), $1] }
t("kb set") { b = mb; "caller" =~ /(caller)/; b.eval("'q' =~ /(q)/"); [$1, b.eval("$1")] }
t("kb nomatch") { b = nob; "caller" =~ /(caller)/; [b.eval("$1"), $1] }
t("late") { pr = late; "c" =~ /(c)/; [pr.binding.eval("$1"), pr.call] }
t("same scope") { "a1" =~ /(a.)/; b = binding; r = b.eval("$1"); b.eval("'b2' =~ /(b.)/"); [r, $1] }
t("same scope proc") { "s" =~ /(s)/; pr = -> {}; "u" =~ /(u)/; [pr.binding.eval("$1"), pr.binding.eval("'v' =~ /(v)/; $1"), $1] }
t("block of method") { def y = yield; "o" =~ /(o)/; pr = y { "i" =~ /(i)/; -> {} }; [pr.binding.eval("$1"), $1] }
t("nested") { pr = cap; "c" =~ /(c)/; [pr.binding.eval("eval('$1')"), pr.binding.eval("binding.eval('$1')"), pr.binding.eval("-> { $1 }.call"), $1] }
t("nested set") { pr = cap; "c" =~ /(c)/; pr.binding.eval("eval(\"'n' =~ /(n)/\")"); [$1, pr.call] }
t("raise") { pr = cap; "c" =~ /(c)/; begin; pr.binding.eval("'r' =~ /(r)/; raise 'x'"); rescue => e; end; [e.message, $1, pr.call] }
t("throw") { pr = cap; "c" =~ /(c)/; v = catch(:x) { pr.binding.eval("'t' =~ /(t)/; throw :x, 1") }; [v, $1, pr.call] }
t("lvset") { pr = cap; "c" =~ /(c)/; b = pr.binding; b.local_variable_set(:zz, 1); [b.eval("zz"), b.eval("$1"), b.dup.eval("$1"), $1] }
t("toplevel") { def top = TOPLEVEL_BINDING.eval("$1"); "m" =~ /(m)/; [top] }
t("in def") { def u(b) = b.eval("$1"); "w" =~ /(w)/; b = binding; u(b) }
t("iter") { pr = cap; 3.times.map { "c#{_1}" =~ /c(.)/; [pr.binding.eval("$1"), $1] } }
t("fiber") { pr = cap; "c" =~ /(c)/; Fiber.new { [pr.binding.eval("$1"), pr.call] }.resume }
t("thread") { b = mb; Thread.new { "th" =~ /(th)/; [b.eval("$1"), $1] }.value }
t("gc") { bs = 200.times.map { |i| pr = cap; pr.binding }; GC.start; 2000.times { "x#{_1}" =~ /x/ }; GC.start; bs.map { _1.eval("$1") }.uniq }
