# A method_missing given to every object takes a call on a builtin value too.
class Object
  def method_missing(n, *a)
    n.to_s.start_with?("z") ? [:object, n, a] : super
  end
end

class Own
  def method_missing(n, *a) = [:own, n, a]
end

class Answers
  def zork(x) = [:answers, x]
end

class Plain; end

p 5.zork(1), "s".zork, nil.zork, [1].zork(2), 1.5.zork, :a.zork, {a: 1}.zork, (1..2).zork, true.zork
[5, "s", nil, :a, 1.5, [1], {a: 1}, 1..2, false, Own.new, Answers.new, Plain.new].each { |x| p x.zork(1) }

[5, "s", nil, Plain.new].each do |x|
  begin
    x.nope
  rescue NoMethodError => e
    puts e.message.sub(/#<Plain.*/, "Plain")
  end
end

module Late
  def zeta(n) = n
end

# A class of its own answers, and the hook has the rest.
class Integer
  include Late
end
[3, "t"].each { |x| p x.zeta(4) }
