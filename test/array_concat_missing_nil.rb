class Parts
  def respond_to_missing?(name, priv = false)
    name == :to_ary || super
  end

  def method_missing(name, *args)
    return super unless name == :to_ary
    [nil, [1], 7][ARGV.size]
  end
end

begin
  [0].concat(Parts.new)
rescue TypeError => e
  puts e.message
end
