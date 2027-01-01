# Process.initgroups(user, gid): a String or what to_str answers names the
# user, and the group too; any other group converts to an Integer. Without the
# privilege the call is Errno::EPERM, with it the groups it left.
def report
  r = yield
  puts "groups #{r.is_a?(Array)}"
rescue Errno::EPERM
  puts "groups true"
rescue TypeError, ArgumentError, RangeError => e
  puts "#{e.class}: #{e.message}"
end

class User
  def to_str = "root"
end

class Group
  def to_int = 0
end

class GroupName
  def to_str = "no-such-group-here"
end

def su(user, gid) = Process.initgroups(user, gid)

report { Process.initgroups("root", 0) }
report { Process::initgroups("root", 0.5) }
report { su("root", Process.gid) }
report { su(User.new, Group.new) }
report { su("root", "no-such-group-here") }
report { su("root", GroupName.new) }
report { su("root", "a\0b") }
report { su("a\0b", 0) }
report { su(nil, 0) }
report { su(:root, 0) }
report { su("root", nil) }
report { su("root", :wheel) }
report { Process.initgroups("root") }
report { Process.initgroups("root", 0, 1) }
