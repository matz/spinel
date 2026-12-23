class Options; def self.k = :top; end
module R3
  proc { class Options; def self.k = :prc; end }.call
  Z = Options
end
p R3::Z, Options.k
