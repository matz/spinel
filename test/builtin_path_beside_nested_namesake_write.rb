# A path through a builtin module reads the builtin's constant when the
# program writes the name only in a nested module of the same name, or at
# the top level.
module Reports
  module Process
    Y = 1
  end
end
begin
  p Process::Y
rescue NameError => e
  p e.message
end
p Reports::Process::Y

ENOENT = 3
p Errno::ENOENT
p ENOENT
