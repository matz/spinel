# A local write whose value is read hands its Array on, as a read of
# the local does: the local is not narrowed to a table of rows.
def each_row(rows)
  rows.each_with_index { |r, i| }
end
$g = (rows = [])
rows << [0.5, 1.5]
p each_row(rows)
p $g
$h = sq = []
sq << [1, 2]
p $h, sq
P = Struct.new(:x)
@k = (ps = [])
ps << P.new(1)
p @k.size, ps.first.x
