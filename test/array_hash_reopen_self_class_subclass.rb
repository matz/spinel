class Array; def own = self.class; end
class Hash; def own = self.class; end
class MyA < Array; end
class MyH < Hash; end
p MyA.new.own, MyH.new.own
