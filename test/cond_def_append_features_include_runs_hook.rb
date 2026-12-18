# A module's own append_features under a condition the run decides: an
# include of the module runs it (and then included) where the def ran,
# mixing nothing in, and mixes the module in where it did not.
module M
  def self.append_features(base) = p([:af, base]) if ARGV.empty?
  def self.included(base) = p([:inc, base])
  def hi = :hi
end
class K
  include M
end
p K.include?(M)
module N
  if ARGV.size < 100 then def self.append_features(base)
    p [:naf, base.name]
  end end
  def ho = :ho
end
class L
  include N
end
p L.include?(N)
module Q
  def self.append_features(base) = p(:qaf) if ARGV.size > 99
  def qq = :qq
end
class R
  include Q
end
p R.include?(Q), R.new.qq
module U
  unless ARGV.size > 99
    def self.append_features(base) = (p :uaf)
  end
end
class V
  include U
end
p V.ancestors.include?(U)
module Out
  module In
    def self.append_features(b) = p(:in) if ARGV.empty?
  end
end
class Z
  include Out::In
end
p Z.include?(Out::In)
