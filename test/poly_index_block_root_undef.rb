# A name defined on Object and undefined there again leaves a boxed nil, Range
# or Hash raising NoMethodError.
class Object
  def rindex = :d
end
class Object
  undef_method :rindex
end

[nil, (1..2), {a: 1}, [9, 1, 1]].each do |v|
  p v.rindex { |x| x == 1 }
rescue NoMethodError => e
  puts e.message[/.*for (an instance of \w+|nil)/]
end
