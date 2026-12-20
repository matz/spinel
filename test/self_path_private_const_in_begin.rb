# A constant made private by `private_constant` inside `begin ... end` in
# the body is private to a `self::` read too: defined?
# answers nil and the read raises NameError, as with the call written in
# the body directly.
module PrivM
  PRIV = true
  begin private_constant :PRIV end
end
module UsesPriv
  include PrivM
  def self.dp = defined? self::PRIV
  def self.rd = self::PRIV
end
p UsesPriv.dp
begin
  p UsesPriv.rd
rescue NameError => e
  puts e.class
end
module Own
  HIDE = 1
  SHOW = 2
  begin
    private_constant :HIDE
  end
  def self.dp = [defined?(self::HIDE), defined?(self::SHOW)]
end
p Own.dp
module Plain
  PRIV = true
  private_constant :PRIV
  def self.dp = defined? self::PRIV
end
p Plain.dp
