# A loop over no entry holds the only method_added in the program. Its block
# leaves the program when the loop is unrolled, and a loop with a block local
# that was asked before is unrolled after all.
class X
  [:a].each do |n|
    m = "#{n}_x"
    define_method(m) { 1 }
  end
end

class Y
  [].each do |n|
    define_method(n) { :method_added }
    define_method("#{n}_b") { 2 }
  end
end

p X.new.a_x, Y.instance_methods(false)
