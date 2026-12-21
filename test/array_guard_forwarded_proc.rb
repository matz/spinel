# A Proc parameter handed on with `&` to a call on a value that is an Array
# only under its is_a? guard: the call was typed as an Array's after the
# forward had seen a boxed receiver, and raised NotImplementedError.
def conv(v, f)
  if v.is_a?(Hash) then v.values.map(&f)
  elsif v.is_a?(Array) then v.map(&f)
  else [f.call(v)]
  end
end
bang = ->(x) { "#{x}!" }
p conv(["x", 1], bang), conv({ 1 => :b }, bang), conv(3, bang)
p conv([[1, 2]], proc { |a, b| [b, a] })
p conv(%w[a b], :upcase.to_proc)
p conv([1, "b"], method(:Array))

def walks(v, f)
  return 0 unless v.is_a?(Array)
  [v.select(&f), v.reject(&f), v.any?(&f), v.all?(&f), v.count(&f), v.find(&f), v.partition(&f),
   v.flat_map(&f), v.group_by(&f), v.each(&f).equal?(v), v.find_index(&f), v.take_while(&f)]
end
p walks([1, "b", nil], ->(x) { x.is_a?(Integer) })
p walks("no", ->(x) { x })

def each_in(v, f)
  v.each(&f) if v.is_a?(Array)
  v.reverse_each(&f) if v.is_a?(Array)
  nil
end
seen = []
each_in([1, "c"], ->(x) { seen << x })
each_in(1, ->(x) { seen << x })
p seen

# from an instance variable
class Conv
  def initialize(f) = @f = f
  def ivar(v) = v.is_a?(Array) ? v.map(&@f) : v
end
c = Conv.new(bang)
p c.ivar([1, "z"]), c.ivar(1)
begin
  conv([1, "a"], ->(x) { raise ArgumentError, "from #{x}" })
rescue ArgumentError => e
  puts e.message
end
