# A wrong count forwarded with `...` to a Time subclass's maker is refused.
class S < Time
  def self.utc(y)
    super(y, "jan", 5)
  end
end
class U < S; def self.utc(...) = super(...); end
begin
  p U.utc(2001, 13).month
rescue ArgumentError => e
  p e.message
end
