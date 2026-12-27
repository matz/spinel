# the fields of Time.new, utc and local as Strings, and the name of a zone object
def t(l) = puts("#{l}: #{(begin; yield; rescue StandardError => e; [e.class, e.message]; end).inspect}")
["1", "01", " 5", "5 ", "5\n", "\t7", "1_0", "1__0", "_1", "0x5", "0b1", "1.5", "+5", "", "a", "5a", "08", "0o7", "5 5", "+01:00", "12:00", "1e1"].each do |s|
  t("day #{s.inspect}") { Time.new(2000, 1, s).day }
  t("hour #{s.inspect}") { Time.new(2000, 1, 1, s).hour }
  t("min #{s.inspect}") { Time.new(2000, 1, 1, 0, s).min }
  t("month #{s.inspect}") { Time.new(2000, s).month }
  t("year #{s.inspect}") { Time.new(s, 1).year }
  t("utc hour #{s.inspect}") { Time.utc(2000, 1, 1, s).hour }
  t("local day #{s.inspect}") { Time.local(2000, 1, s).day }
  t("sec #{s.inspect}") { Time.utc(2000, 1, 1, 0, 0, s).sec }
end
class Z
  def initialize(n) = @n = n
  def name = @n
  def utc_to_local(t) = t + 3600
  def local_to_utc(t) = t - 3600
end
[:sym, "str", nil].each { |n| t("zone #{n.inspect}") { Time.at(0, in: Z.new(n)).strftime("%Z %z") } }
