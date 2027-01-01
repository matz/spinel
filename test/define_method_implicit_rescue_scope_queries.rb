# A define_method block with an implicit rescue is expanded into a def by
# moving its clauses out of the block, with the macro's locals replaced by
# their values. A clause that asks about its own scope or place in the
# source still answers for the block: `defined?(name)` is a local variable,
# and `__LINE__` the line as written.
class Foo
  def self.defined_check(name)
    define_method("#{name}_d") do
      raise "x"
    rescue
      defined?(name)
    end
  end

  def self.line_check(name)
    define_method("#{name}_l") do
      raise "x"
    rescue
      __LINE__
    end
  end

  defined_check :foo
  line_check :bar
end

p Foo.new.foo_d, Foo.new.bar_l
