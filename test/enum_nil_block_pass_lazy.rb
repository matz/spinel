# A block argument that is always nil makes the call blockless: its
# Enumerator walks the receiver's each when it is used, not when it is made.
class E
  def each
    puts "each called"
    yield 1
    yield 2
  end
end

pr = nil
e = E.new.to_enum
%i[map select reject sort_by collect find_all filter each_with_index].each do |m|
  x = case m
      when :map then e.map(&pr)
      when :select then e.select(&pr)
      when :reject then e.reject(&pr)
      when :sort_by then e.sort_by(&pr)
      when :collect then e.collect(&pr)
      when :find_all then e.find_all(&pr)
      when :filter then e.filter(&pr)
      else e.each_with_index(&pr)
      end
  puts "#{m}: #{x.class}"
end

y = e.map(&pr)
puts "made map"
p y.to_a
z = e.each_with_index(&pr)
puts "made each_with_index"
p z.to_a
q = e.select(&pr)
puts "made select"
p q.to_a
