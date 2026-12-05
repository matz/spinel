# An inherited class method run through a send with a computed name
# writes the receiving class's @ivar, as a direct call does.
class Record
  def self.register(name)
    @log ||= []
    @log << name
  end

  def self.log = @log

  def self.via(m, name) = send(m, name)
end

class Person < Record
end

class Animal < Record
end

class Plant < Record
  m = [:register].first
  send(m, :p)
end

m = [:register, :log].first
Person.send(m, :b)
Animal.public_send(m, :d)
k = [Person, Animal].last
k.__send__(m, :e)
Person.via(m, :f)
p Person.log, Animal.log, Plant.log, Record.log

# The defining class's own method, sent to the defining class and to a
# subclass and its subclass.
class Base
  def self.register(n)
    @log ||= []
    @log << n
  end

  def self.log = @log
end

class Mid < Base
end

class Leaf < Mid
end

n = [:register].first
Mid.send(n, 1)
Leaf.send(n, 3)
Base.send(n, 2)
p Mid.log, Leaf.log, Base.log

# A send of the program's own `self.send` stays a call of that method, which a
# subclass's copy of the caller still runs for its own @ivar
class Sender
  def self.send(value)
    @log = value
  end

  def self.run
    @marker = 1
    send(:payload)
  end

  def self.log = @log
end

class SenderSub < Sender; end
SenderSub.run
p SenderSub.log, Sender.log

# A class-body call inside a conditional runs the class's own method, which a
# computed send on a subclass leaves in place
class Keeper
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  if ARGV.empty?
    record(:base)
  end
end

class KeeperSub < Keeper; end
kname = :noop
p KeeperSub.send(kname), Keeper.log

# Calls a class body runs below its own statements, in every wrapper: the
# class's method stays in place for a computed send on a subclass
NM = :noop
class KCase
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  case ARGV.size
  when 0
    record(:case)
  end
end
class KCaseSub < KCase; end
p KCaseSub.send(NM), KCase.log

class KCaseElse
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  case ARGV.size
  when 5
    noop
  else
    record(:caseelse)
  end
end
class KCaseElseSub < KCaseElse; end
p KCaseElseSub.send(NM), KCaseElse.log

class KBegin
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  begin
    record(:begin)
  rescue StandardError
    noop
  ensure
    noop
  end
end
class KBeginSub < KBegin; end
p KBeginSub.send(NM), KBegin.log

class KRescue
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  begin
    raise "x"
  rescue StandardError
    record(:rescue)
  end
end
class KRescueSub < KRescue; end
p KRescueSub.send(NM), KRescue.log

class KEnsure
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  begin
    noop
  ensure
    record(:ensure)
  end
end
class KEnsureSub < KEnsure; end
p KEnsureSub.send(NM), KEnsure.log

class KWhile
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  n = 0
  while n < 1
    record(:while)
    n += 1
  end
end
class KWhileSub < KWhile; end
p KWhileSub.send(NM), KWhile.log

class KUntil
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  n = 0
  until n > 0
    record(:until)
    n += 1
  end
end
class KUntilSub < KUntil; end
p KUntilSub.send(NM), KUntil.log

class KAnd
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  ARGV.empty? && record(:and)
end
class KAndSub < KAnd; end
p KAndSub.send(NM), KAnd.log

class KOr
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  ARGV.any? || record(:or)
end
class KOrSub < KOr; end
p KOrSub.send(NM), KOr.log

class KModIf
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  record(:modif) if ARGV.empty?
end
class KModIfSub < KModIf; end
p KModIfSub.send(NM), KModIf.log

class KModUnless
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  record(:modunless) unless ARGV.any?
end
class KModUnlessSub < KModUnless; end
p KModUnlessSub.send(NM), KModUnless.log

class KEach
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  [1].each { record(:each) }
end
class KEachSub < KEach; end
p KEachSub.send(NM), KEach.log

class KTap
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  tap { record(:tap) }
end
class KTapSub < KTap; end
p KTapSub.send(NM), KTap.log

class KSelfRecv
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  if ARGV.empty?
    self.record(:selfrecv)
  end
end
class KSelfRecvSub < KSelfRecv; end
p KSelfRecvSub.send(NM), KSelfRecv.log

class KTernary
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  ARGV.empty? ? record(:ternary) : noop
end
class KTernarySub < KTernary; end
p KTernarySub.send(NM), KTernary.log

class KNested
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  if ARGV.empty?
    [1].each { ARGV.empty? && record(:nested) }
  end
end
class KNestedSub < KNested; end
p KNestedSub.send(NM), KNested.log

class KParen
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  (record(:paren))
end
class KParenSub < KParen; end
p KParenSub.send(NM), KParen.log

# The same with a literal-symbol send in the class body, which runs its target
SEND_NOOP = :noop
class KSend
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  send(:record, :base)
end
class KSendSub < KSend; end
p KSendSub.send(SEND_NOOP), KSend.log

class KUSend
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  __send__(:record, :base)
end
class KUSendSub < KUSend; end
p KUSendSub.send(SEND_NOOP), KUSend.log

class KPSend
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  public_send(:record, :base)
end
class KPSendSub < KPSend; end
p KPSendSub.send(SEND_NOOP), KPSend.log

class KSelfSend
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  self.send(:record, :base)
end
class KSelfSendSub < KSelfSend; end
p KSelfSendSub.send(SEND_NOOP), KSelfSend.log

class KSelfUSend
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  self.__send__(:record, :base)
end
class KSelfUSendSub < KSelfUSend; end
p KSelfUSendSub.send(SEND_NOOP), KSelfUSend.log

class KSelfPSend
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  self.public_send(:record, :base)
end
class KSelfPSendSub < KSelfPSend; end
p KSelfPSendSub.send(SEND_NOOP), KSelfPSend.log

class KNSend
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  if ARGV.empty?
    send(:record, :base)
  end
end
class KNSendSub < KNSend; end
p KNSendSub.send(SEND_NOOP), KNSend.log

class KNUSend
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  ARGV.empty? && __send__(:record, :base)
end
class KNUSendSub < KNUSend; end
p KNUSendSub.send(SEND_NOOP), KNUSend.log

class KNPSend
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  [1].each { public_send(:record, :base) }
end
class KNPSendSub < KNPSend; end
p KNPSendSub.send(SEND_NOOP), KNPSend.log

class KNSelfSend
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  begin
    self.send(:record, :base)
  ensure
    noop
  end
end
class KNSelfSendSub < KNSelfSend; end
p KNSelfSendSub.send(SEND_NOOP), KNSelfSend.log

class KStrSend
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  send("record", :base)
end
class KStrSendSub < KStrSend; end
p KStrSendSub.send(SEND_NOOP), KStrSend.log

# a class that defines its own `send` (`public_send`) runs it by the name
# as written: a class-body, class-method or constant `send(:payload)` calls
# that method, which a computed send on the subclass copies
class OwnSend
  def self.send(v) = @log = v
  def self.log = @log
  send(:payload)
end
class OwnSendSub < OwnSend; end
p OwnSendSub.send(SEND_NOOP), OwnSend.log, OwnSendSub.log

class OwnPSend
  def self.public_send(v) = @log = v
  def self.log = @log
  public_send(:payload) if OwnPSend.respond_to?(:log)
end
class OwnPSendSub < OwnPSend; end
p OwnPSendSub.public_send(SEND_NOOP), OwnPSend.log, OwnPSendSub.log

class OwnSendRec
  def self.record(v) = @log = v
  def self.send(v) = @log = v
  def self.log = @log
  send(:payload)
end
class OwnSendRecSub < OwnSendRec; end
m = :record
p OwnSendRecSub.send(m), OwnSendRecSub.record(:r), OwnSendRec.log, OwnSendRecSub.log

class OwnSendGo
  def self.send(v) = @log = v
  def self.go = send(:payload)
  def self.log = @log
end
class OwnSendGoSub < OwnSendGo; end
OwnSendGo.go
p OwnSendGoSub.send(SEND_NOOP), OwnSendGo.log, OwnSendGoSub.log

class OwnSendConst
  def self.send(v) = @log = v
  def self.log = @log
end
class OwnSendConstSub < OwnSendConst; end
OwnSendConst.send(:payload)
p OwnSendConstSub.send(SEND_NOOP), OwnSendConst.log, OwnSendConstSub.log

class OwnPSendLocal
  def self.public_send(v) = @log = v
  def self.noop = :ok
  def self.log = @log
end
class OwnPSendLocalSub < OwnPSendLocal; end
k = OwnPSendLocal
p k.public_send(:payload), OwnPSendLocalSub.__send__(SEND_NOOP), OwnPSendLocal.log

# a class builder's block is a class body: a call nested in it runs on the class
BuiltRec = Class.new do
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  if log.nil?
    record(:base)
  end
  [1].each { record(:blk) }
end
class BuiltRecSub < BuiltRec; end
p BuiltRecSub.send(SEND_NOOP), BuiltRec.log, BuiltRecSub.log

# a Struct or Data block is a class body too
StRec = Struct.new(:a) do
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  record(:st) if log.nil?
end
class StRecSub < StRec; end
p StRecSub.send(SEND_NOOP), StRec.log, StRecSub.log

DaRec = Data.define(:a) do
  def self.record(v) = @log = v
  def self.noop = :ok
  def self.log = @log
  if log.nil?
    record(:da)
  end
end
class DaRecSub < DaRec; end
p DaRecSub.send(SEND_NOOP), DaRec.log, DaRecSub.log
