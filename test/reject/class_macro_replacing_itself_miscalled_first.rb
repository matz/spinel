# A method whose define_singleton_method replaces it, called first with a
# count it cannot take and then with one it takes: the second call runs the
# replacement's body too, so its attr_reader of a computed name stays
# refused, whatever the order of the two calls.
module M
  def memo
    x = :zed
    define_singleton_method(:memo) { attr_reader(x); x }
    x
  end
end

class A
  extend M
end

k = [A, 1][ARGV.size]
begin
  k.memo(1)
rescue ArgumentError
  puts $!.message
end
p A.memo, A.memo
a = A.new
a.instance_variable_set(:@zed, 5)
p a.respond_to?(:zed)
