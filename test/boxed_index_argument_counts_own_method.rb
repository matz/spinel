# `[]` and `[]=` with a count the class does not take, on a value of any class
# in a program where one class has both methods.
S = Struct.new(:q)
class Plain; end
class Own
  def [](a, b = 0) = "own #{a} #{b}"
  def []=(a, b, c)
    puts "own #{a} #{b} #{c}"
  end
end

def try
  yield
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end

ALL = [Own.new, S.new(1), Plain.new, 1.5, nil, 1..2, Time.at(0), {1 => 2}, [1, 2, 3]]
ALL.each { |x| try { p x[] } }
ALL.each { |x| try { p x[0, 1] } }
ALL.each { |x| try { x[0, 1] = 5; puts "stored" } }
