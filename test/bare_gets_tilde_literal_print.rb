# A bare gets is ARGF's (Kernel#gets) beside a ~ on a regexp literal and a
# bare print, which read $_; a bare print prints $_
gets
p(~/u/)
p(~/(t+)/, $1)
print
gets
print
def last
  gets
  [~/n/, $_]
end
p last
p $_
$stdout.print
