# Array#== and Hash#== ask the respond_to? of the program for to_ary and to_hash, with the name alone
class Yes
  def respond_to?(*a) = (puts "Yes asked #{a}"; a[0] == :to_ary || a[0] == :to_hash)
  def ==(o) = (puts "Yes#=="; true)
end
class No
  def to_ary = [1]
  def to_hash = {}
  def respond_to?(n, all = false) = false
  def ==(o) = (puts "No#=="; true)
end
class Hides
  def respond_to?(n, all = false) = false
  def respond_to_missing?(n, all) = true
  def ==(o) = (puts "Hides#=="; true)
end
class Two
  def respond_to?(n, all) = true
  def ==(o) = true
end
class Raises
  def respond_to?(n) = raise("no answer")
  def ==(o) = true
end
class Sub < Array; end
[Yes.new, No.new, Hides.new, Two.new, Raises.new].each do |o|
  [-> { [1] == o }, -> { [1] != o }, -> { [[1]] == [o] }, -> { [[1]].include?(o) }, -> { Sub.new([1]) == o },
   -> { { a: 1 } == o }, -> { [{ a: 1 }] == [o] }].each_with_index do |c, i|
    puts "#{o.class} #{i} #{c.call}"
  rescue => e
    puts "#{o.class} #{i} #{e.class} #{e.message}"
  end
end
