class Held
  def initialize
    @h = {a: 1, b: 2, c: 3}
  end

  def flip
    @h = @h.to_a.reverse.to_h
  end

  def fill
    @h.each_key { |k| @h[k] = 105 }
  end

  def walk
    p @h.each_slice(2).to_a
    p(@h.each_cons(2) { |x| break x.last })
    p(@h.each_entry { |x| p x })
    p(@h.reverse_each { |k, v| p [k, v] })
    p @h.lazy.map { |k, v| [v, k] }.to_a
  end
end

held = Held.new
held.walk
held.flip
held.walk
held.fill
held.walk
