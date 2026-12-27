# A parameter default that returns, yields, asks block_given? or reads a
# local an earlier default wrote runs in the method's own frame, as in CRuby.
def dflt(a, b = (return :early; 1)) = [a, b]
p dflt(1), dflt(1, 2)

def ret_blk(v = [1].each { return :r }) = v
p ret_blk

def n(a = (y = 10), b = y) = [a, b]
p n, n(1), n(1, 2)

def kw(a: (y = 1), b: y) = [a, b]
p kw, kw(a: 5), kw(b: 7)

def bg(x = block_given?) = x
p bg, bg {}, bg(:given) {}

def yd(x = yield) = x
p yd { 5 }, yd(6)

class A
  def self.g(x = block_given?) = x
end
p A.send(:g) { 6 }, A.g

def lam(v = -> { return 4 }.call) = v
p lam

def same(a = (y = 10; y + 1)) = a
p same

def ordered((x, y), seed: (x = 3), before: x) = [seed, before, x, y]
p ordered([7, 8])
# self.block_given? in a default asks the method's own block too
def pd_self_bg(x = self.block_given?) = x
p pd_self_bg {}, pd_self_bg

# an earlier default that writes more than 64 locals, and a later one that reads the last
def many_locals(a = (v1 = 1; v2 = 2; v3 = 3; v4 = 4; v5 = 5; v6 = 6; v7 = 7; v8 = 8; v9 = 9; v10 = 10; v11 = 11; v12 = 12; v13 = 13; v14 = 14; v15 = 15; v16 = 16; v17 = 17; v18 = 18; v19 = 19; v20 = 20; v21 = 21; v22 = 22; v23 = 23; v24 = 24; v25 = 25; v26 = 26; v27 = 27; v28 = 28; v29 = 29; v30 = 30; v31 = 31; v32 = 32; v33 = 33; v34 = 34; v35 = 35; v36 = 36; v37 = 37; v38 = 38; v39 = 39; v40 = 40; v41 = 41; v42 = 42; v43 = 43; v44 = 44; v45 = 45; v46 = 46; v47 = 47; v48 = 48; v49 = 49; v50 = 50; v51 = 51; v52 = 52; v53 = 53; v54 = 54; v55 = 55; v56 = 56; v57 = 57; v58 = 58; v59 = 59; v60 = 60; v61 = 61; v62 = 62; v63 = 63; v64 = 64; v65 = 65), b = v65) = b
p many_locals
