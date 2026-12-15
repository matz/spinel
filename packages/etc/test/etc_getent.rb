# Etc.getpwent and Etc.getgrent step the walk over the user and group
# databases one entry at a time: setpwent starts it from the first,
# endpwent ends it, and at the end the step answers nil. Etc.passwd and
# Etc.group without a block take the same step, as CRuby's do.
require "etc"

Etc.setpwent
first = Etc.getpwent
p first.class
n = 1
n += 1 while Etc.getpwent
p Etc.getpwent
Etc.setpwent
p Etc.getpwent.name == first.name
p Etc.passwd.class
Etc.endpwent
p Etc.setpwent
p Etc.endpwent

all = []
Etc.passwd { |u| all << u.name }
p all.size == n
p all.first == first.name

Etc.setgrent
g = Etc.getgrent
p g.class
p g.gid.is_a?(Integer)
p Etc.group.class
p Etc.endgrent

# a walk inside another of the same database raises RuntimeError
begin
  Etc.passwd { |u| Etc.passwd { |v| } }
rescue RuntimeError => e
  p e.message
end
begin
  Etc.group { |g| Etc.group { |h| } }
rescue RuntimeError => e
  p e.message
end
p(Etc.passwd { |u| Etc.group { |g| } })
Etc.passwd { |u| }
p :walk_again
