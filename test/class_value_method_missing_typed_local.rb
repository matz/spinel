# A local typed as a Proc or a File is no class value: its call is not split for the classes that answer the name by
# a method_missing of their own.
class Base
  def self.method_missing(name, *args) = [:missing, name, args]
  def self.respond_to_missing?(name, all = false) = true
end

class Own
  def self.arity = :own
end

def pick(i) = [Base, Own, ->(a, b) { a }][i]

def count(&func) = func.arity

p count { |a, b| a }
p count(&pick(2))
p [Base, Own].map { |k| k.arity }

def each_arity(ks)
  ks.each { |k| p k.arity }
end
each_arity([Base, Own])
