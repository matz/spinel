class Box
  def self.vis(hide) = hide ? :private : :public
  def self.apply(hide, name)
    v = hide ? :private : :public
    r = send(v, name) { |x| raise "ran" }
    r
  end
  def self.apply2(hide, name) = __send__(vis(hide), name) { break 9 }
  def self.plain(hide, name) = send(vis(hide), name)
  def secret; "b"; end
  def open; "o"; end
end
p Box.apply(true, :secret)
begin; Box.new.secret; rescue NoMethodError => e; puts e.message; end
p Box.apply(false, "secret")
p Box.new.secret
p Box.apply2(true, :open)
begin; Box.new.open; rescue NoMethodError => e; puts e.message; end
p Box.plain(false, :open)
p Box.new.open
