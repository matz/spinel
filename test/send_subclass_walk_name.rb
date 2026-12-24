# a subclass's method named like a builtin walk, reached by a computed send
# with a block on self, is the subclass's
class Page
  def lit(n, a) = public_send(n, *a) { |x| [x, self.class] }
end
class Home < Page
  def step(t) = block_given? ? yield(t) : "s#{t}"
  def inject(t) = yield(t)
  def scan(t) = yield(t)
  def combination(t) = yield(t)
  def permutation(t) = yield(t)
  def product(t) = yield(t)
  def zip(t) = yield(t)
end

%w[step inject scan combination permutation product zip].each do |n|
  p Home.new.lit(n, [4])
  begin
    Page.new.lit(n, [4])
  rescue NoMethodError => e
    puts e.message
  end
end
