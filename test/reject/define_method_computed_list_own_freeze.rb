# A loop over a computed list is refused where `X[n]` may call what the program's own Hash#freeze answered
class Hash
  def freeze
    ->(s) { s << "!" }
  end
end
class C
  MUTATE = {}.freeze
  LIST = %i[x].freeze
  LIST.map(&:to_s).each do |n|
    define_method("#{n}_size") { MUTATE[n]; n.size }
  end
end
c = C.new
p c.x_size, c.x_size
