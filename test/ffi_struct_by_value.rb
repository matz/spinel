# spinel: not-cruby -- the spinel-native FFI DSL; the .expected is authored
# An ffi_func arg or return spec naming an ffi_struct of the same module
# passes that struct by value, as raylib's Color / Vector2 / Rectangle are.
# The Ruby side holds the struct's pointer (Name_new's), the C side gets and
# gives the struct itself. Each struct here takes another path through the
# x86-64 / AArch64 ABI: four bytes packed in one integer register, two floats
# in a vector register, mixed int + double, and one too big for registers
# (memory).
module Geo
  ffi_source <<~C
    #include <stdint.h>
    typedef struct { uint8_t r, g, b, a; } C_Color;
    typedef struct { float x, y; } C_Vec2;
    typedef struct { int id; double w; } C_Mix;
    typedef struct { double x, y, w, h; } C_Rect;
    int color_sum(C_Color c) { return c.r + c.g + c.b + c.a; }
    C_Color color_make(int r, int g, int b) { C_Color c = { r, g, b, 255 }; return c; }
    C_Vec2 vec2_add(C_Vec2 a, C_Vec2 b) { C_Vec2 v = { a.x + b.x, a.y + b.y }; return v; }
    double mix_weigh(C_Mix m, int k) { return m.id * k + m.w; }
    C_Rect rect_grow(C_Rect r, double by) { C_Rect o = { r.x - by, r.y - by, r.w + 2 * by, r.h + 2 * by }; return o; }
    double rect_area(int pad, C_Rect r, C_Color tint) { return (r.w + pad) * (r.h + pad) + tint.a; }
  C

  ffi_func :color_sum,  [:Color], :int
  ffi_func :color_make, [:int, :int, :int], :Color
  ffi_func :vec2_add,   [:Vec2, :Vec2], :Vec2
  ffi_func :mix_weigh,  [:Mix, :int], :double
  ffi_func :rect_grow,  [:Rect, :double], :Rect
  ffi_func :rect_area,  [:int, :Rect, :Color], :double

  # declared after the functions using them: resolved once all are in
  ffi_struct :Color, [[:r, :uint8], [:g, :uint8], [:b, :uint8], [:a, :uint8]]
  ffi_struct :Vec2,  [[:x, :float], [:y, :float]]
  ffi_struct :Mix,   [[:id, :int], [:w, :double]]
  ffi_struct :Rect,  [[:x, :double], [:y, :double], [:w, :double], [:h, :double]]
end

c = Geo.Color_new
Geo.Color_set_r(c, 10)
Geo.Color_set_g(c, 20)
Geo.Color_set_b(c, 30)
Geo.Color_set_a(c, 40)
puts Geo.color_sum(c)

made = Geo.color_make(1, 2, 3)
puts [Geo.Color_get_r(made), Geo.Color_get_g(made), Geo.Color_get_b(made), Geo.Color_get_a(made)].inspect
puts Geo.color_sum(Geo.color_make(100, 50, 25))

a = Geo.Vec2_new
Geo.Vec2_set_x(a, 1.5)
Geo.Vec2_set_y(a, -2.0)
b = Geo.Vec2_new
Geo.Vec2_set_x(b, 0.25)
Geo.Vec2_set_y(b, 4.0)
v = Geo.vec2_add(a, b)
puts Geo.Vec2_get_x(v)
puts Geo.Vec2_get_y(v)
# the answer is a fresh struct: the arguments are unchanged
puts Geo.Vec2_get_x(a)

m = Geo.Mix_new
Geo.Mix_set_id(m, 7)
Geo.Mix_set_w(m, 0.5)
puts Geo.mix_weigh(m, 3)

r = Geo.Rect_new
Geo.Rect_set_x(r, 10.0)
Geo.Rect_set_y(r, 20.0)
Geo.Rect_set_w(r, 4.0)
Geo.Rect_set_h(r, 6.0)
g = Geo.rect_grow(r, 1.0)
puts [Geo.Rect_get_x(g), Geo.Rect_get_y(g), Geo.Rect_get_w(g), Geo.Rect_get_h(g)].inspect
puts Geo.rect_area(2, g, c)

# in a loop, the struct an answer is fed back in
acc = Geo.Vec2_new
3.times { acc = Geo.vec2_add(acc, b) }
puts Geo.Vec2_get_y(acc)

# nil is no struct
begin
  Geo.color_sum(nil)
rescue TypeError => e
  puts e.message
end
