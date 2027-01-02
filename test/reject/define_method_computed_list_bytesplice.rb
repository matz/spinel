# The String a loop's list made, changed by bytesplice where a method hands it on
class C
  LIST = %i[x].freeze
  LIST.map(&:to_s).each do |n|
    define_method("#{n}_value") { n }
  end
end
v = C.new.x_value
v.bytesplice(0, 1, "z")
p C.new.x_value
