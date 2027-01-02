# The String a loop's list made, handed to the block of a fetch
class C
  LIST = %i[x].freeze
  LIST.map(&:to_s).each do |n|
    define_method("#{n}_size") do
      {}.fetch(n) { |s| s << "!" }
      n.size
    end
  end
end
c = C.new
p c.x_size, c.x_size
