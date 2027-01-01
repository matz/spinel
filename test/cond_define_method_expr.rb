def rt_flag(n)
  ARGV.size + n > 0
end

class BaseTick
  def tick
    yield 1
  end
end

class AndFalse < BaseTick
  rt_flag(0) && define_method(:tick) { |&b| b.call(9) }
end

class AndTrue < BaseTick
  VAL = rt_flag(1) && define_method(:tick) { |&b| b.call(9) }
end

class OrSkip < BaseTick
  VAL = rt_flag(1) || define_method(:tick) { |&b| b.call(9) }
end

class OrRun < BaseTick
  VAL = rt_flag(0) || define_method(:tick) { |&b| b.call(9) }
end

class RescueSkip < BaseTick
  (raise if rt_flag(0)) rescue define_method(:tick) { |&b| b.call(9) }
end

class RescueRun < BaseTick
  (raise if rt_flag(1)) rescue define_method(:tick) { |&b| b.call(9) }
end

class BaseNum
  def tick = 1
end

class AndDefFalse < BaseNum
  VAL = rt_flag(0) && def tick = 9
end

class AndDefTrue < BaseNum
  VAL = rt_flag(1) && def tick = 9
end

class RescueDefSkip < BaseNum
  (raise if rt_flag(0)) rescue def tick = 9
end

class RescueDefRun < BaseNum
  (raise if rt_flag(1)) rescue def tick = 9
end

class AndPrivFalse < BaseNum
  rt_flag(0) && private(def tick = 9)
end

class AndPrivTrue < BaseNum
  rt_flag(1) && private(def tick = 9)
end

class CapFalse < BaseTick
  v = 9
  rt_flag(0) && define_method(:tick) { |&b| b.call(v) }
end

class CapTrue < BaseTick
  v = 9
  rt_flag(1) && define_method(:tick) { |&b| b.call(v) }
end

class NoSuperFalse
  rt_flag(0) && define_method(:tick) { |&b| b.call(9) }
end

class NoSuperTrue
  rt_flag(1) && define_method(:tick) { |&b| b.call(9) }
end

class ValUncond
  VAL = define_method(:tick) { 9 }
end

class OrWriteSkip < BaseNum
  x = rt_flag(1)
  x ||= define_method(:tick) { 9 }
  VAL = x
end

class OrWriteRun < BaseNum
  x = rt_flag(0)
  x ||= define_method(:tick) { 9 }
  VAL = x
end

class AndWriteSkip < BaseNum
  x = rt_flag(0)
  x &&= def tick = 9
  VAL = x
end

class AndWriteRun < BaseNum
  x = rt_flag(1)
  x &&= def tick = 9
  VAL = x
end

class CustomDefiner
  def self.define_method(name, &blk)
    [:custom, name, blk.call]
  end
  VAL = rt_flag(1) && define_method(:tick) { 9 }
end

class BaseAry
  def to_ary = [1, 2]
end

class PrivAttrStmt
  private attr_reader :to_ary
  def initialize = @to_ary = [5, 6]
  def mine = to_ary
end

class PubAttrStmt
  public attr_reader :to_ary
  def initialize = @to_ary = [7, 8]
end

class ProtAccStmt
  protected attr_accessor :to_ary
  def initialize = @to_ary = [9, 10]
end

class PrivDefStmt
  private(def to_ary = [11, 12])
  def mine = to_ary
end

class AndPrivAttrFalse < BaseAry
  VAL = rt_flag(0) && private(attr_reader :to_ary)
  def initialize = @to_ary = [20, 21]
end

class AndPrivAttrTrue < BaseAry
  VAL = rt_flag(1) && private(attr_reader :to_ary)
  def initialize = @to_ary = [22, 23]
  def mine = to_ary
end

class AndProtAccFalse < BaseAry
  VAL = rt_flag(0) && protected(attr_accessor :to_ary)
  def initialize = @to_ary = [24, 25]
end

class AndProtAccTrue < BaseAry
  VAL = rt_flag(1) && protected(attr_accessor :to_ary)
  def initialize = @to_ary = [26, 27]
end

class AndPrivDmFalse < BaseAry
  x = [30, 31]
  VAL = rt_flag(0) && private(define_method(:to_ary) { x })
end

class AndPrivDmTrue < BaseAry
  x = [32, 33]
  VAL = rt_flag(1) && private(define_method(:to_ary) { x })
  def mine = to_ary
end

class AndSendPrivAttrFalse < BaseAry
  VAL = rt_flag(0) && send(:private, attr_reader(:to_ary))
  def initialize = @to_ary = [34, 35]
end

class AndSendPrivAttrTrue < BaseAry
  VAL = rt_flag(1) && send(:private, attr_reader(:to_ary))
  def initialize = @to_ary = [36, 37]
  def mine = to_ary
end

class AndSendPrivDmFalse < BaseNum
  VAL = rt_flag(0) && send(:private, define_method(:tick) { 9 })
end

class AndSendPrivDmTrue < BaseNum
  VAL = rt_flag(1) && send(:private, define_method(:tick) { 9 })
  def mine = tick
end

class SendPrivAttrStmt
  send(:private, attr_reader(:to_ary))
  def initialize = @to_ary = [38, 39]
  def mine = to_ary
end

p [:and_false, AndFalse.new.tick { |x| x }]
p [:and_true, AndTrue::VAL, AndTrue.new.tick { |x| x }]
p [:or_skip, OrSkip::VAL, OrSkip.new.tick { |x| x }]
p [:or_run, OrRun::VAL, OrRun.new.tick { |x| x }]
p [:rescue_skip, RescueSkip.new.tick { |x| x }]
p [:rescue_run, RescueRun.new.tick { |x| x }]
p [:and_def_false, AndDefFalse::VAL, AndDefFalse.new.tick]
p [:and_def_true, AndDefTrue::VAL, AndDefTrue.new.tick]
p [:rescue_def_skip, RescueDefSkip.new.tick]
p [:rescue_def_run, RescueDefRun.new.tick]
p [:and_priv_false, AndPrivFalse.new.respond_to?(:tick), AndPrivFalse.new.respond_to?(:tick, true)]
p [:and_priv_true, AndPrivTrue.new.respond_to?(:tick), AndPrivTrue.new.respond_to?(:tick, true)]
p [:cap_false, CapFalse.new.tick { |x| x }]
p [:cap_true, CapTrue.new.tick { |x| x }]
p [:nosuper_false, NoSuperFalse.new.respond_to?(:tick), (NoSuperFalse.new.tick { |x| x } rescue :nomethod)]
p [:nosuper_true, NoSuperTrue.new.respond_to?(:tick), NoSuperTrue.new.tick { |x| x }]
p [:val_uncond, ValUncond::VAL, ValUncond.new.tick]
p [:orw_skip, OrWriteSkip::VAL, OrWriteSkip.new.tick]
p [:orw_run, OrWriteRun::VAL, OrWriteRun.new.tick]
p [:andw_skip, AndWriteSkip::VAL, AndWriteSkip.new.tick]
p [:andw_run, AndWriteRun::VAL, AndWriteRun.new.tick]
p [:custom, CustomDefiner::VAL]
p [:priv_attr_s, (a, b = PrivAttrStmt.new; [a, b]), PrivAttrStmt.new.mine, PrivAttrStmt.new.respond_to?(:to_ary), PrivAttrStmt.new.respond_to?(:to_ary, true)]
p [:pub_attr_s, (a, b = PubAttrStmt.new; [a, b]), PubAttrStmt.new.to_ary]
p [:prot_acc_s, (a, b = ProtAccStmt.new; [a, b]), ProtAccStmt.new.respond_to?(:to_ary), ProtAccStmt.new.respond_to?(:to_ary, true)]
p [:priv_def_s, (a, b = PrivDefStmt.new; [a, b]), PrivDefStmt.new.mine, PrivDefStmt.new.respond_to?(:to_ary), PrivDefStmt.new.respond_to?(:to_ary, true)]
p [:and_pa_f, AndPrivAttrFalse::VAL, (a, b = AndPrivAttrFalse.new; [a, b]), AndPrivAttrFalse.new.to_ary, AndPrivAttrFalse.new.respond_to?(:to_ary)]
p [:and_pa_t, AndPrivAttrTrue::VAL, (a, b = AndPrivAttrTrue.new; [a, b]), AndPrivAttrTrue.new.mine, AndPrivAttrTrue.new.respond_to?(:to_ary), AndPrivAttrTrue.new.respond_to?(:to_ary, true)]
p [:and_pac_f, AndProtAccFalse::VAL, (a, b = AndProtAccFalse.new; [a, b]), AndProtAccFalse.new.to_ary, AndProtAccFalse.new.respond_to?(:to_ary)]
p [:and_pac_t, AndProtAccTrue::VAL, (a, b = AndProtAccTrue.new; [a, b]), AndProtAccTrue.new.respond_to?(:to_ary), AndProtAccTrue.new.respond_to?(:to_ary, true)]
p [:and_pdm_f, AndPrivDmFalse::VAL, (a, b = AndPrivDmFalse.new; [a, b]), AndPrivDmFalse.new.to_ary, AndPrivDmFalse.new.respond_to?(:to_ary)]
p [:and_pdm_t, AndPrivDmTrue::VAL, (a, b = AndPrivDmTrue.new; [a, b]), AndPrivDmTrue.new.mine, AndPrivDmTrue.new.respond_to?(:to_ary), AndPrivDmTrue.new.respond_to?(:to_ary, true)]
p [:and_spa_f, AndSendPrivAttrFalse::VAL, (a, b = AndSendPrivAttrFalse.new; [a, b]), AndSendPrivAttrFalse.new.to_ary, AndSendPrivAttrFalse.new.respond_to?(:to_ary)]
p [:and_spa_t, AndSendPrivAttrTrue::VAL, (a, b = AndSendPrivAttrTrue.new; [a, b]), AndSendPrivAttrTrue.new.mine, AndSendPrivAttrTrue.new.respond_to?(:to_ary), AndSendPrivAttrTrue.new.respond_to?(:to_ary, true)]
p [:and_sdm_f, AndSendPrivDmFalse::VAL, AndSendPrivDmFalse.new.tick, AndSendPrivDmFalse.new.respond_to?(:tick)]
p [:and_sdm_t, AndSendPrivDmTrue::VAL, AndSendPrivDmTrue.new.mine, AndSendPrivDmTrue.new.respond_to?(:tick), AndSendPrivDmTrue.new.respond_to?(:tick, true)]
p [:spa_s, (a, b = SendPrivAttrStmt.new; [a, b]), SendPrivAttrStmt.new.mine, SendPrivAttrStmt.new.respond_to?(:to_ary), SendPrivAttrStmt.new.respond_to?(:to_ary, true)]

# Two definitions of a name in one visibility call: the later one is in force
class WordTwoDefs
  def m = 0
  def go = m
  VAL = ARGV.empty? && private(def m = 1, def k = 5, def m = 2)
end
class WordDefAndDm
  def m = 0
  def go = m
  VAL = ARGV.empty? && private(def m = 1, define_method(:m) { 2 }, define_method(:k) { 3 })
end
p [:word_two_defs, WordTwoDefs::VAL, WordTwoDefs.new.go, WordTwoDefs.new.respond_to?(:m)]
class WordNameError
  def m = 0
  def go = m
  begin
    ARGV.empty? && private(def m = 1, define_method(:m) { 2 }, :zzz)
  rescue NameError => e
    VAL = e.class
  end
end
p [:word_def_dm, WordDefAndDm::VAL, WordDefAndDm.new.go, WordDefAndDm.new.respond_to?(:m), WordDefAndDm.new.respond_to?(:m, true)]
p [:word_name_error, WordNameError::VAL, WordNameError.new.go, WordNameError.new.respond_to?(:m)]

# main's own define_method answers the call
def self.define_method(name, &blk) = [:main, name, blk.call]
main_val = define_method(:tick) { 9 }
p main_val
