$g = 1
begin; raise "z"; rescue => $g; end
p $g.class
@i = 1
begin; raise "w"; rescue => @i; end
p @i.class
class V
  @@c = 1
  def self.go
    begin; raise "x"; rescue => @@c; end
    @@c.class
  end
end
p V.go
h = {}
begin; raise "q"; rescue => h[:e]; end
p h[:e].class
