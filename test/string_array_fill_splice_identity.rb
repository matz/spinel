# Boxed String spliced or filled into a String Array preserves String identity.
sp_arr = [+"old"]
sp_s = +"keep"
sp_box = [sp_s, 1]
sp_arr[0, 1] = sp_box[0]
sp_s << "!"
sp_fill_arr = [+"old2"]
sp_s2 = +"fill"
sp_box2 = [sp_s2, 2]
sp_fill_arr.fill(sp_box2[0], 0, 1)
sp_s2 << "?"
p [sp_arr[0], sp_s, sp_arr[0].equal?(sp_s),
   sp_fill_arr[0], sp_s2, sp_fill_arr[0].equal?(sp_s2)]
