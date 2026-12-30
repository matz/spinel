# A class held in a variable, called with a splat by a name every object has
# only as one of Kernel's private methods: the builtin class or module that has
# it as a class method answers, any other raises NoMethodError.
def try = (yield) rescue "#{$!.class}: #{$!.message}"

def open_on(k, *a) = k.open(*a)
file = open_on(File, "/dev/null", "r")
p file.class, file.path
file.close
p open_on(Dir, ".").class
p try { open_on(String, "x") }
p try { open_on(File) }

def rand_on(k, *a) = k.rand(*a)
p rand_on(Random, 1..1), rand_on(Kernel, 1), rand_on(Random).class
p try { rand_on(Integer, 3) }

def format_on(k, *a) = k.format(*a)
p format_on(Kernel, "%d-%s", 3, "x")
p try { format_on(Object, "%d", 1) }

def integer_on(k, *a) = k.Integer(*a)
p integer_on(Kernel, "12"), integer_on(Kernel, "12", 8)
p try { integer_on(Kernel, "z") }

def puts_on(k, *a) = k.puts(*a)
puts_on(Kernel, 1, "two", [3])
p try { puts_on(File, 1) }

# the arguments run once, before the error
def noted(x) = (puts "args"; [x])
def open_noted(k) = k.open(*noted("/dev/null"))
p try { open_noted(Integer) }
open_noted(File).close

# Process's exit and abort are Kernel's, and take as many arguments
def ends = begin yield; rescue SystemExit => e; [e.status, e.message]; end
def exit_direct(*a) = Process.exit(*a)
p ends { exit_direct }, ends { exit_direct(3) }, ends { exit_direct(false) }, ends { exit_direct(true) }
p try { exit_direct(1, 2) }
def abort_direct(*a) = Process.abort(*a)
p ends { abort_direct }

def exit_on(k, *a) = k.exit(*a)
p ends { exit_on(Process) }, ends { exit_on(Process, 4) }, ends { exit_on(Kernel, false) }
p try { exit_on(String, 4) }, try { exit_on(Process, 1, 2) }

# with a block written on the call
def path_in(k, *a) = k.open(*a) { |x| x.path }
p path_in(File, "/dev/null", "r"), path_in(Dir, ".")
p try { path_in(String, ".") }
def path_of(k, *a) = k.open(*a) { _1.path }
p path_of(File, "/dev/null"), path_of(Dir, ".")
class Opener
  def initialize(k) = @k = k
  def go(*a) = @k.open(*a) { |x| x.class }
end
p Opener.new(File).go("/dev/null"), Opener.new(Dir).go(".")
