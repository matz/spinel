class B; def get = 1; alias old get; end
p B.new.get
class B; def get = 2; end
p B.new.old
