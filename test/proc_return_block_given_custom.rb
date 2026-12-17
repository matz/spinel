# A proc that returns and calls block_given?, in a class with its own
# block_given? and in one without.
class K
  define_method(:block_given?) { :custom }
  def run
    proc { return 1 if ARGV.size > 99; block_given? }.call
  end
  def run_h
    proc { return({ a: 1 }) if ARGV.size > 99; block_given? }.call
  end
  def plain = block_given?
  def ret_early
    proc { return :early }.call
    :late
  end
end
p K.new.run
p K.new.run_h
p K.new.plain
p(K.new.plain { })
p K.new.ret_early
class L
  def run
    proc { return 1 if ARGV.size > 99; block_given? }.call
  end
end
p L.new.run
p(L.new.run { })
