# Regexp#options, #casefold?, #names and #source on a boxed receiver, where
# a module of the program defines a method of the same name: the call
# returns the Regexp's value, through `__send__` and as a plain call, and
# raises NoMethodError for another receiver at the same call.
module M
  def options = "m"
  def casefold? = "m"
  def names = "m"
  def source = "m"
end

def pred(o, op) = o.__send__(op)
p pred([], :empty?)
p pred(/a/i, :options)

def opts(o) = o.options
p opts(/a/i)
p opts([/b/m, 1].first)
p [/a/i, [], "s", 5].map { |o| opts(o) rescue $!.class }

def cf(o) = o.casefold?
p cf([/d/i, 1].first)
def nm(o) = o.names
p nm([/(?<x>e)/, 1].first)
def src(o) = o.source
p src([/c/, 1].first)
p [/a/i, [], "s"].map { |o| src(o) rescue $!.class }

p(([].__send__(:options) rescue $!.class))
p(("s".__send__(:options) rescue $!.class))
