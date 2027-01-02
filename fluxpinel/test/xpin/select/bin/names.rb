# The names of a compiled program that the interpreter uses: constants
# that are not classes, and methods of the top level. spinel keeps the
# first ones in C variables and the second ones in C functions, and no
# table names them. With `xpin compile --select`, the program gives each
# constant to the interpreter, and the interpreter defines the methods
# from this file.
require_relative "../lib/limits"

TOTALS = [:start, 0]
RATE = 1.5
UNSEEN = 1 if ARGV

def note(v) = TOTALS << v

def scaled(n, by = RATE)
  n * by
end

# A method that names a global variable: the interpreter has another copy
# of the variable, so it does not define the method.
$calls = 0
def calls = $calls += 1

p load(File.join(__dir__, "../plugins", ARGV.fetch(0, "names.rb")))
p TOTALS
p calls

# Four defs of one name. The last one is the method of the program, and
# it names a global variable: the interpreter keeps no copy of the first
# two.
def again = 1
def again = 2
def again = $calls
def again = $calls + 1

# The reverse order: the interpreter has the last def.
def back = $calls
def back = 2

# `$/` is a variable of the program too: the interpreter answers its
# default value, and not the value that the program gave it.
def separator = $/
