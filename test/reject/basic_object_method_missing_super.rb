# The program's own BasicObject#method_missing calls super. BasicObject has
# nothing above it, so CRuby's super calls method_missing again, as
# method_missing(:method_missing, name, *args) on the receiver, whose chain
# runs from its start: Plain's hook, then this one, again and again until
# SystemStackError for a name neither answers. The split that lowers Plain's
# hook took the chain for one it could not follow and raised NoMethodError
# for :zz, which Plain's hook answers (6 in CRuby). Refused at the super.
class Plain
  def method_missing(name, *args) = name == :zz ? 6 : super
  def respond_to_missing?(name, priv = false) = name == :zz || super
end
class BasicObject
  def method_missing(name, *args) = name == :yy ? 8 : super
end
p Plain.new.zz
p Plain.new.yy
