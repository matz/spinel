# A class macro stores its Array argument in a table, reads it again, and changes it through the table after
class K
  def self.tr = (@tr ||= {})
  def self.tr2 = @tr2
  def self.st(name, to: [])
    tr[name] = to
    to.each { |t| define_method("to_#{t}_#{name}") { t } }
    tr[name] << :late
  end
  @tr2 = [[]]
  st :idle, to: [:run]
  st :b, to: [:go, :gone]
end
p K.instance_methods(false).sort, K.tr, K.tr2
