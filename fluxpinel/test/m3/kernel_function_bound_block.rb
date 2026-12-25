# A function of Kernel bound to an object, with a block
def t(l) = puts("#{l}: #{(begin; yield; rescue StandardError, NotImplementedError => e; "#{e.class} #{e.message[/\A[^\n]*/][0, 90].gsub(/0x\h+/, "")}"; end).inspect}")
class K < BasicObject; include ::Kernel; end
class P < BasicObject; end
class O; end
class U; undef_method :lambda, :proc, :catch, :loop, :format; end
class D; def lambda = 1; def proc = 1; def catch(*) = 1; def loop = 1; end
M = ->(m) { Kernel.instance_method(m) }
{ K: K, P: P, O: O, U: U, D: D }.each do |n, c|
  o = c.new
  t("#{n} lambda") { l = M.(:lambda).bind_call(o) { |x| x }; [l.lambda?, l.call(3)] }
  t("#{n} proc") { l = M.(:proc).bind_call(o) { |x| x }; [l.lambda?, l.call(3)] }
  t("#{n} catch") { M.(:catch).bind_call(o, :q) { throw :q, 5 } }
  t("#{n} loop") { i = 0; M.(:loop).bind_call(o) { break i if (i += 1) > 3 } }
  t("#{n} loop bind") { i = 0; M.(:loop).bind(o).call { raise StopIteration if (i += 1) > 3 }; i }
  t("#{n} tap") { r = 0; M.(:tap).bind_call(o) { r = 1 }; r }
  t("#{n} then") { M.(:then).bind_call(o) { 7 } }
  t("#{n} format") { M.(:format).bind_call(o, "%d", 4) }
  t("#{n} at_exit") { M.(:at_exit).bind_call(o) { }.class }
  t("#{n} open") { M.(:open).bind_call(o, "/dev/null") { |f| f.class } }
  t("#{n} Integer blk") { M.(:Integer).bind_call(o, "4") { } }
  t("#{n} define") { M.(:define_singleton_method).bind_call(o, :zz) { 9 } }
  t("#{n} enum") { M.(:to_enum).bind_call(o, :each) { 9 }.size }
  t("#{n} catch none") { M.(:catch).bind_call(o) { |tag| throw tag, 8 } }
  t("#{n} srand") { M.(:rand).bind_call(o, 1) { } }
end
