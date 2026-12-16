# A sibling matcher replaces the slot before binding the nested window.
class Two
  def self.===(v) = v == 2
end
class Swap
  def self.===(v)
    $outer[0] = [9, 9, 2]
    true
  end
end
$outer = [[1, 2], 4]
case $outer
in [[*head, Two => value, *tail], Swap]
  p head, value, tail
else
  puts "no"
end
