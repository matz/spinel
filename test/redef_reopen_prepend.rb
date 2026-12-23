module M; def get = 3; end
class B; def get = 1; end
p B.new.get
class B; prepend M; end
p B.new.get
class B; def get = 2; end
p B.new.get
