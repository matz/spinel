# A capture of a method defined nowhere, on a class constant written under a
# condition, raises CRuby's NameError where the constant is set.
KC = Class.new if ARGV.empty?
begin
  KC.method(:k)
rescue NameError => e
  p e.message
end
class KD; end if ARGV.empty?
begin
  KD.method(:k)
rescue NameError => e
  p e.message
end
class KE
  def self.k = 5
end if ARGV.empty?
p KE.method(:k).call
KF = Class.new if ARGV.size > 5
begin
  KF.method(:k)
rescue NameError => e
  p e.message
end
