# A class-body macro with deeply nested loops over 64-element Arrays must hit
# the cumulative step budget and refuse quickly rather than exhausting memory.
class Module
  def nested_loop_macro
    a = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
         16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31,
         32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47,
         48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63]
    last = 0
    a.each do |i|
      a.each do |j|
        a.each do |k|
          a.each do |l|
            last = i
          end
        end
      end
    end
    class_eval("def self.done = #{last}")
  end
end

class C
  nested_loop_macro
end
p C.done
