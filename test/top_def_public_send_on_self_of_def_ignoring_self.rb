# A receiverless public_send in a top-level method run on another object,
# of a private top-level def whose body does not read self: the call keeps
# its visibility check on that object, as for one that reads self, also for
# a def made in a block
def tr = yield rescue $!.message
def later(x) = [:later, x]
1.times { def inblk(x) = [:inblk, self.class, x] }
def pt = [self.class, public_send(:later, 4)]
def pi = [self.class, public_send(:inblk, 4)]
p tr { pt }, tr { :q.send(:pt) }, tr { "s".send(:pt) }
p tr { pi }, tr { :q.send(:pi) }, tr { 5.public_send(:inblk, 1) }
