module Pre
  def self.prepended(b)
    b.extend(Pm)
  end
  module Pm
    def pm = :pm
  end
  def z = "pre-" + super
end
