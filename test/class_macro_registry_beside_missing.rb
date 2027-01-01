# A class macro's registries in a program where another class has a method_missing, a hash and an eql? of its own.
class Proxy
  def method_missing(n, *) = n
  def respond_to_missing?(*) = true
  def hash = 5
  def eql?(o) = true
end
class Form
  LIST = []
  class << self
    attr_reader :names
  end
  @names = []
  def self.fields = @fields ||= []
  def self.table = (@table ||= {})
  def self.make(name)
    fields << name
    names.append(name)
    LIST.push(name)
    table[name] = 1
    table.store("#{name}2", 2)
    define_method("#{name}?") { name }
  end
  make :a
end
p Form.new.a?, Form.fields, Form.names, Form::LIST, Form.table, Proxy.new.foo
