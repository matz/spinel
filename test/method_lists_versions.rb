# Method lists and respond_to? answer as of where they run, for defs that
# may not have run there: defs in blocks that may run no time, class methods
# a list runs ahead of, several unordered defs in class methods, a module's
# accessor under a condition beside a computed send.

class Later
end
[1].each { p Later.singleton_methods }
def Later.z = 1
p Later.singleton_methods

class Blk
  ARGV.each { def bz = nil }
  [1].each { def bq = nil }
end
p Blk.instance_methods(false).sort

module BlkMod
  ARGV.each { def bz = nil }
  [1].each { def bq = nil }
end
p BlkMod.instance_methods(false).sort
p BlkMod.method_defined?(:bz), BlkMod.method_defined?(:bq)

module Mix
  if ARGV.size > 99 then attr_accessor :value end
  def mix_a = 1
end
def mix_list = Mix.instance_methods(false).sort
p mix_list

module Fn
  def c = 3
  def self.two
    module_function :c
  end
  def self.str = module_function("c")
end
def fn_list = [Fn.singleton_methods.sort, Fn.respond_to?(:c)]
p fn_list
Fn.str
p fn_list

class Two
  def self.a = (def Two.z = 1)
  def self.b = (def Two.z = 2)
end
def two_list = [Two.singleton_methods.sort, Two.respond_to?(:z)]
p two_list
Two.b
p two_list
p Two.z

def try(o, m) = o.send(m)
p try(1, :class)
