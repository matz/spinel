# `@ast.relation ||= v` where a superclass reads @ast and each subclass puts
# an object of another class in it.
class InsertStmt
  attr_accessor :relation, :count
end

class DeleteStmt
  attr_accessor :relation, :count
end

class Mgr
  attr_reader :ast
end

class InsertMgr < Mgr
  def initialize
    @ast = InsertStmt.new
  end

  def insert(rel)
    @ast.relation ||= rel
    @ast.relation
  end

  def bump
    @ast.count ||= 1
    @ast.count &&= @ast.count + 1
    @ast.count += 5
  end
end

class DeleteMgr < Mgr
  def initialize
    @ast = DeleteStmt.new
  end

  def retarget(rel) = @ast.relation &&= rel
end

m = InsertMgr.new
p m.insert(:users), m.insert(:posts)
p m.bump, m.ast.count
d = DeleteMgr.new
p d.retarget(:tags), d.ast.relation
d.ast.relation = :users
p d.retarget(:tags), d.ast.relation
