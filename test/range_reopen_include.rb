# include? and === the program defines in Range, on a Range of Strings or Floats.
module ActiveSupport
  module CompareWithRange
    def ===(value)
      if value.is_a?(::Range)
        cover?(value)
      else
        super
      end
    end

    def include?(value)
      if value.is_a?(::Range)
        cover?(value)
      else
        super
      end
    end
  end
end
Range.prepend(ActiveSupport::CompareWithRange)

def t(n)
  puts "#{n} #{yield.inspect}"
rescue => e
  puts "#{n} #{e.class}: #{e.message}"
end
t(:s_val) { [("a".."d").include?("c"), ("a".."d").include?("e"), ("a".."d") === "b", ("a".."d").include?("bb")] }
t(:s_range) { [("a".."d").include?("b".."c"), ("a".."d") === ("b".."c"), ("a".."d").include?("c".."e"), ("a".."d").include?("a".."d")] }
t(:s_excl) { [("a"..."d").include?("d"), ("a"..."d").include?("a".."d"), ("a"..."d").include?("a"..."d"), ("a".."d").include?("a"..."e"), ("a".."d").include?("a"..."f"), ("a".."d").include?("a"..."a"), ("a"..."d") === "c"] }
t(:s_beginless) { [(.."d").include?("a".."b"), (.."d") === "c", (.."d").include?(.."c"), ("a".."d").include?(.."c")] }
t(:s_endless) { [("b"..).include?("c".."d"), ("b"..) === "z", ("b"..).include?("c"..), ("a".."d").include?("b"..)] }
t(:s_beginless_val) { (.."d").include?("c") }
t(:s_endless_val) { ("b"..).include?("c") }
t(:f_val) { [(1.0..5.0).include?(2.0), (1.0..5.0).include?(9), (1.0..5.0) === 2, (1.0..5.0).include?("a")] }
t(:f_range) { [(1.0..5.0).include?(2.0..3.0), (1.0..5.0) === (2..3), (1.0..5.0).include?(0.0..1.0), (1.0..5.0).include?(1..5)] }
t(:f_excl) { [(1.0...5.0).include?(5.0), (1.0...5.0).include?(1.0...5.0), (1.0...5.0) === (2.0..5.0)] }
t(:f_open) { [(..5.0).include?(1.0..2.0), (..5.0) === 3.0, (1.0..).include?(2.0..), (1.0..) === 0.5, (1.0..5.0).include?(2.0..)] }
t(:i_still) { [(1..5).include?(2..3), (1..5) === 3, (1...5).include?(5), (1..).include?(2..)] }
t(:case_s) { ["c", "z"].map { |x| case x when "a".."d" then "in" else "out" end } }
t(:case_f) { case 2.5 when 1.0..3.0 then "in" else "out" end }
t(:grep) { ["b", "x"].grep("a".."d") }
t(:grep_range) { [("b".."c"), ("x".."z")].grep("a".."d").size }
t(:all_pat) { ["b", "c"].all?("a".."d") }
t(:in_pattern) do
  case "c"
  in "a".."d" then 1
  else 2
  end
end
t(:block) { ["b", "x"].map { ("a".."d").include?(_1) } }
t(:mixed) { [("a".."c"), (1.0..2.0), (1..2)].map { _1.include?(_1) } }
def pick(r) = r.include?("b")
t(:param) { [pick("a".."c"), pick(1..2), pick(["b"])] }
t(:send) { ("a".."d").send(:include?, "b".."c") }
t(:method_obj) { ("a".."d").method(:include?).call("b".."c") }
t(:respond) { [("a".."d").respond_to?(:include?), ("a".."d").member?("c"), ("a".."d").cover?("b".."c")] }
# the exclusive end of an argument past the end of a String Range
p ("a".."d").cover?("a"..."e"), ("a".."d").cover?("a"..."f")
