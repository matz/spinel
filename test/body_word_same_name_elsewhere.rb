# a class method that runs a visibility word, in a class with subclasses,
# where another class or module has a method of the same name
class Par
  def tok = "par"
  def self.hide = private(:tok)
end
class Kid < Par; end
class Own < Par
  def tok = "own"
end

module Mod
  def mt = "mt"
  def self.hide = private(:mt)
end
class Inc
  include Mod
end

class Base; end
class Other < Base
  def ot = "ot"
  def self.hide = private(:ot)
end
class Other
  def more = 1
end

def ask(n) = [Par, Kid, Own, Mod, Inc, Other].map { |k| k.method_defined?(n) }
def try
  yield
rescue NoMethodError => e
  e.name
end

p ask(:tok), ask(:mt), ask(:ot)
Mod.hide
p ask(:tok), ask(:mt), ask(:ot)
Par.hide
p ask(:tok), ask(:mt), ask(:ot)
Other.hide
p ask(:tok), ask(:mt), ask(:ot)
p try { Par.new.tok }, try { Kid.new.tok }, try { Own.new.tok }
p try { Inc.new.mt }, try { Other.new.ot }, Other.new.more
