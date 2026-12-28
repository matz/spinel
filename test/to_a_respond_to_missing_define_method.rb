# Array() asks a respond_to_missing? that define_method made
class Two
  define_method(:respond_to_missing?) { |name, all| name == :to_a && all }
  def method_missing(n, *a) = n == :to_a ? [:two] : super
end
class No
  define_method(:respond_to_missing?) { |name, all| false }
  def method_missing(n, *a) = n == :to_a ? [:no] : super
end
class Rest
  define_method(:respond_to_missing?) { |*a| a == [:to_a, true] }
  def method_missing(n, *a) = n == :to_a ? [:rest] : super
end
class One
  define_method(:respond_to_missing?) { |name| true }
  def method_missing(n, *a) = n == :to_a ? [:one] : super
end
[Two.new, No.new, Rest.new, One.new].each do |v|
  p Array(v).map { |x| x.is_a?(Symbol) ? x : x.class }
rescue ArgumentError => e
  puts e.message
end
