# system takes its options from a variable, a method's answer, a splat and an object of a class below Hash
class Opts < Hash
end
def opts = { chdir: "/" }
def run(*a) = system(*a)
def run2(cmd, h) = Kernel.system("sh", "-c", cmd, h)
IN = 'test "$PWD" = /'
h = { chdir: "/" }
p system("sh", "-c", IN, h), system(IN, h), system("sh", "-c", IN, opts), h
p run("sh", "-c", IN, h), run({ "SY" => "x" }, 'test "$SY" = x'), run("exit 1"), run(IN, chdir: "/")
p run2(IN, h), run2("exit 1", {}), run2("exit 0", { exception: true })
o = Opts.new
o[:chdir] = "/"
p system("sh", "-c", IN, o), o
e = Opts.new
e["SY"] = "x"
p system(e, "sh", "-c", 'test "$SY" = x'), system(e, 'test "$SY$PWD" = x/', o)
word = "two words"
p system("test", "two words", "=", word), system("test", word.upcase, "=", word), $?.exitstatus
p system("no_such_command_sov", word), $?.exitstatus
a = ["test", "1", "=", "1"]
p system(*a), system("test", *["2", "="], "2"), system(*["exit 3"]), $?.exitstatus
def try
  p yield
rescue ArgumentError, TypeError, RuntimeError, SystemCallError => x
  puts "#{x.class}: #{x.message}"
end
try { system("exit 4", { exception: true }.dup) }
try { system("exit 0", h.merge(bogus: 1)) }
try { system("echo", word, 3.to_i) }
try { system(*[]) }
try { run }
try { system("no_such_command_sov", word, h.merge(exception: true)) }
