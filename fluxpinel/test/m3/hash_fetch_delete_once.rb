class Key
  attr_reader :calls

  def initialize(&action)
    @calls = []
    @action = action
  end

  def hash
    @calls << :hash
    @action.call if @action
    7
  end

  def eql?(other)
    @calls << :eql
    true
  end
end

[nil, false, :value].each do |value|
  h = {Key.new => value}
  key = Key.new
  p h.fetch(key) { :missing }, key.calls
  key = Key.new
  p h.delete(key) { :missing }, key.calls, h.size
end

h = {Key.new => nil}
key = Key.new { h[:added] = true }
p h.delete(key) { :missing }, key.calls, h.keys
h = {other: 1}
key = Key.new { h.clear }
p h.delete(key) { :missing }, key.calls
