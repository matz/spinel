# puts of a boxed value whose #to_s ends in a newline writes that one
# newline, as it does for a value of a known class.
class Line
  def to_s = "line\n"
end

class Plain
  def to_s = "plain"
end

class Empty
  def to_s = ""
end

class Rec < Struct.new(:a)
  def to_s = "rec #{a}\n"
end

class Klass
  def self.to_s = "Klass!\n"
end

class Span < Range
  def to_s = "span\n"
end

all = [Line.new, Plain.new, Empty.new, Rec.new(1), Klass, Span.new(1, 2), :"sym\n", "str\n", "a".."b\n", nil, 3]
all.each { |v| puts v }
puts all
puts all[0], all[1], all[3]
puts [[all[0]], [all[6], [all[3]]]]
puts [:"x\n", :y]
$stdout.puts all[0], all[3]
$stdout.puts(all)
print all[0], all[1], "\n"
one = ARGV.empty? ? Line.new : 5
puts one
puts "#{one}|"
