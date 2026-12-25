
# A bare call of an undefined builtin method in the body of the class, or in a method of it, does not find it
module Mix; end
def bare(name, args = [])
  c = Class.new { def there = 1; def self.run(n, a) = eval("#{n}(*a)") }
  c.singleton_class.send(:undef_method, name)
  c.class_eval("#{name}(*args)", __FILE__, __LINE__) rescue p([$!.class, $!.name])
  c.run(name, args) rescue p([$!.class, $!.name])
end
{ attr_accessor: [:x], attr_reader: [:x], define_method: [:x], include: [Mix], prepend: [Mix], alias_method: %i[a there],
  const_set: [:A, 1], private: [:there], instance_method: [:there], method_defined?: [:there], extend: [Mix], puts: ["no"],
  const_get: [:String], remove_method: [:there], name: [], public: [], new: [], format: ["a"] }.each { |n, a| bare(n, a) }
class Bare
  class << self; undef_method :attr_accessor; end
end
begin
  class Bare; attr_accessor :x; end
rescue NoMethodError => e
  p e.name, e.message
end
class Under < Bare; end
begin
  class Under; attr_accessor :x; end
rescue NoMethodError => e
  p e.name
end
class Still
  class << self
    undef_method :include
    def include(*) = :own
  end
  p include(Mix)
end
class Missed
  class << self
    undef_method :attr_reader
    def method_missing(n, *a) = [:mm, n, a]
  end
  p attr_reader(:q)
end
class Inst
  undef_method :puts, :format
  def go = puts("x")
  def fmt = format("%d", 1)
end
p((Inst.new.go rescue $!.name), (Inst.new.fmt rescue $!.name))
module Modl
  class << self; undef_method :module_function; end
end
begin
  module Modl; module_function; end
rescue NameError => e
  p e.class, e.name
end
