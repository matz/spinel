module M
  def self.prepended(base) = puts("prepended #{base}")
end
