# unsetenv_others in each call that starts a program
def t(l) = puts("#{l}: #{(begin; yield; rescue StandardError, ScriptError => e; "#{e.class} #{e.message[0, 100]}"; end).inspect}")
ENV["ZSECRET"] = "s"
def o(*a, **k) = (r, w = IO.pipe; pid = Process.spawn(*a, out: w, **k); w.close; Process.wait(pid); r.read.lines.grep(/ZSECRET|^A=|^PATH=/).map { |x| x[0, 5] }.sort)
t("spawn") { o({ "A" => "1" }, "/usr/bin/env", unsetenv_others: true) }
t("spawn false") { o({ "A" => "1" }, "/usr/bin/env", unsetenv_others: false) }
t("spawn nil") { o("/usr/bin/env", unsetenv_others: nil) }
t("spawn noenv") { o("/usr/bin/env", unsetenv_others: true) }
t("spawn sh") { o({ "A" => "1" }, "env; true", unsetenv_others: true).first(1) }
t("system") { system({ "A" => "1" }, "/usr/bin/env | grep -c ZSECRET", unsetenv_others: true) }
t("popen") { IO.popen({ "A" => "1" }, ["/usr/bin/env"], unsetenv_others: true) { |f| f.read } }
t("popen2") { IO.popen([{ "A" => "1" }, "/usr/bin/env", { unsetenv_others: true }]) { |f| f.read } }
t("popen str") { IO.popen({ "A" => "1" }, "/usr/bin/env", unsetenv_others: true) { |f| f.read } }
t("exec") { pid = fork { exec({ "A" => "1" }, "/usr/bin/env", unsetenv_others: true) }; Process.wait(pid); $?.exitstatus }
# a key that is no option of the call
t("bad spawn") { Process.spawn("true", bogus: 1) }
t("bad spawn 2") { spawn("true", "bogus" => 1) }
t("bad system") { system("true", bogus: 1) }
t("system exception") { system("exit 3", exception: true) }
t("bad exec") { exec("true", bogus: 1) }
t("popen") { IO.popen("echo hi", bogus: 1) { |f| f.read } }
t("good") { system({ "A" => "1" }, "true", in: File::NULL, out: File::NULL, 2 => 1, pgroup: true, chdir: "/", close_others: true) }
