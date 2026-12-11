# Prologue features named only in methods codegen never writes out
# (Marshal, match registers, $0, $\) do not turn on the Marshal vtable,
# last-match tracking, program-name setup, or output record separator (#8401).
# absent: sp_marshal_v sp_marshal_mark_active sp_marshal_obj_dump sp_re_track_last sp_program_name sp_print_ors
# present: sp_A_hi
class A
  def hi
    print "ok\n"
    1
  end

  def dead
    $\ = "!"
    [Marshal.dump(self), $1, $0]
  end
end

puts A.new.hi
