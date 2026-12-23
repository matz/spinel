# name, to_s and inspect in a block evaluated on a Class value are that class's, not the lexical class's
class Plain; end
class Other; def self.name = "custom"; end

class Reader
  def self.bare(k) = k.class_eval { name }
  def self.on_self(k) = k.class_eval { self.name }
  def self.all(k) = k.class_exec { [name, to_s, inspect, self] }
  def self.in_string(k) = k.module_eval { "#{name}!" }
  def self.instance(k) = k.instance_eval { name }
  def self.own = [1].map { name }
  def inst(k) = k.class_eval { name }
end

p Reader.bare(Plain), Reader.on_self(Plain), Reader.all(Plain)
p Reader.in_string(Plain), Reader.instance(Plain), Reader.new.inst(Plain)
p Reader.bare(Other), Reader.on_self(Other), Reader.own
pick = ARGV.empty? ? Plain : Reader
p Reader.bare(pick), Reader.on_self(pick)
[Plain, Reader].each { |k| p Reader.bare(k) }
def top(k) = k.class_eval { name }
p top(Plain)
