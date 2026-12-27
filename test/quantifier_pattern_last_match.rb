# any?, all?, none? and one? with a Regexp leave the match of the deciding
# element in `$~`, and a method that asks one keeps the match to itself
RE = /(\d)/
class Box
  include Enumerable
  def each
    yield "a1"
    yield "b2"
  end
end

def strings = ["zz", "a1", "b2"].any?(/(\d)/)
def mixed = [3, "a1"].any?(RE)
def symbols = [:a1, :a2].all?(RE)
def hash = { "a" => 1 }.none?(RE)
def given(list, pattern) = list.one?(pattern)
def own
  r = ["zz", "a1", "b2"].any?(RE)
  [r, $~[0], $1]
end

"q9" =~ /q/
p strings, mixed, symbols, hash, given(["a1", "zz"], RE), given([:b2, 4], RE)
p $~[0]
p own
p $~[0]

pattern = [RE, 1][ARGV.size]
[RE, pattern].each do |re|
  "q9" =~ /q/
  p ["zz", "a1", "b2"].any?(re), $~
  "q9" =~ /q/
  p ["a1", "zz", "b2"].all?(re), $~
  "q9" =~ /q/
  p ["a1", "b2", "c3"].one?(re), $~
  "q9" =~ /q/
  p ["x", "y"].none?(re), $~
  "q9" =~ /q/
  p [3, "a1", :b2].any?(re), $~
  "q9" =~ /q/
  p [:a1, :b2].all?(re), $~
  "q9" =~ /q/
  p({ "a1" => 1 }.any?(re), $~)
  "q9" =~ /q/
  p({ "a1" => 1 }.all?(re), $~)
  "q9" =~ /q/
  p ["a1", "b2"].each.any?(re), $~
  "q9" =~ /q/
  p Box.new.all?(re), $~
  "q9" =~ /q/
  p [].any?(re), $~
end
"q9" =~ /q/
p ["a1"].any?(String), ["a1"].none?("b"), $~
