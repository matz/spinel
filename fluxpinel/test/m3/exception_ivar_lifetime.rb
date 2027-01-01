class Failure < StandardError
  attr_reader :details

  def initialize(i)
    @details = [i, "x" * 512]
    @missing = nil
    super("failed")
  end
end

saved = Failure.new(3)
saved.instance_variable_set(:@self, saved)
200.times { |i| Failure.new(i) }
GC.start
p saved.details.first, saved.instance_variables, saved.instance_variable_defined?(:@missing)
p saved.remove_instance_variable(:@self).equal?(saved)
copy = saved.exception("copy")
saved.remove_instance_variable(:@missing)
GC.start
p copy.message, copy.details.first, copy.instance_variables
p saved.instance_variables
loaded = Marshal.load(Marshal.dump(copy))
p loaded.details.first, loaded.instance_variables

frozen = RuntimeError.new("fixed")
frozen.instance_variable_set(:@tag, 7)
frozen.set_backtrace(["line"])
frozen.freeze
begin
  raise frozen
rescue RuntimeError => e
  p e.instance_variable_get(:@tag), e.backtrace
end
begin
  frozen.instance_variable_set(:@tag, 8)
rescue FrozenError => e
  p e.class
end
