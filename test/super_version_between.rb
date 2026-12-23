class B; def get = 1; end
class S < B
  def get = super + 1
end
p S.new.get
class B; def get = 5; end
p S.new.get
