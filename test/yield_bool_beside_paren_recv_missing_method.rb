# A block whose value is a call no class answers on a parenthesized
# receiver, at a yield another site's block types a boolean.
class YbpGadget
end
module YbpChk
  def self.check
    raise "FAIL" unless yield
    puts "ok"
  end
  def self.count
    n = yield
    p n
  end
end
YbpChk.check { 1 + 1 == 2 }
begin
  YbpChk.check { (p 1; YbpGadget.new).save(1) }
rescue NoMethodError => e
  puts e.message
end
YbpChk.count { 3 }
begin
  YbpChk.count { (print "x\n"; YbpGadget.new).size }
rescue NoMethodError => e
  puts e.message
end
