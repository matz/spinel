# strftime reads a width before the colons of %:z, copies an E or O
# modifier before a directive that takes none as written, and pads no empty
# zone name.
t = Time.utc(2024, 3, 5, 7, 8, 9)
l = Time.new(2024, 12, 31, 23, 59, 59, "+05:30")
p t.strftime("%10:z|%-5:z|%_8::z|%03:z"), l.strftime("%10:z|%_8::z")
p t.strftime("%Ey %Oz %Ea %OY %Ob %Od %EC %Q")
p l.strftime("[%10Z][%_8Z][%Z]"), t.strftime("[%6Z]")
