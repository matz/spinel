S = Struct.new(:x)
class << S
  undef_method :[]
end

chain = [1].lazy.map do |x|
  class << S
    alias saved []
  end
  :completed
end

# Repeated definitions share one version cell. Its history can exceed
# the dispatch arm limit without losing a later undef or restoration.
def S.[](x) = x + 0; def S.[](x) = x + 1; def S.[](x) = x + 2; def S.[](x) = x + 3
def S.[](x) = x + 4; def S.[](x) = x + 5; def S.[](x) = x + 6; def S.[](x) = x + 7
def S.[](x) = x + 8; def S.[](x) = x + 9; def S.[](x) = x + 10; def S.[](x) = x + 11
def S.[](x) = x + 12; def S.[](x) = x + 13; def S.[](x) = x + 14; def S.[](x) = x + 15
def S.[](x) = x + 16; def S.[](x) = x + 17; def S.[](x) = x + 18; def S.[](x) = x + 19
def S.[](x) = x + 20; def S.[](x) = x + 21; def S.[](x) = x + 22; def S.[](x) = x + 23
def S.[](x) = x + 24; def S.[](x) = x + 25; def S.[](x) = x + 26; def S.[](x) = x + 27
def S.[](x) = x + 28; def S.[](x) = x + 29; def S.[](x) = x + 30; def S.[](x) = x + 31
def S.[](x) = x + 32; def S.[](x) = x + 33; def S.[](x) = x + 34; def S.[](x) = x + 35
def S.[](x) = x + 36; def S.[](x) = x + 37; def S.[](x) = x + 38; def S.[](x) = x + 39
def S.[](x) = x + 40; def S.[](x) = x + 41; def S.[](x) = x + 42; def S.[](x) = x + 43
def S.[](x) = x + 44; def S.[](x) = x + 45; def S.[](x) = x + 46; def S.[](x) = x + 47
def S.[](x) = x + 48; def S.[](x) = x + 49; def S.[](x) = x + 50; def S.[](x) = x + 51
def S.[](x) = x + 52; def S.[](x) = x + 53; def S.[](x) = x + 54; def S.[](x) = x + 55
def S.[](x) = x + 56; def S.[](x) = x + 57; def S.[](x) = x + 58; def S.[](x) = x + 59
def S.[](x) = x + 60; def S.[](x) = x + 61; def S.[](x) = x + 62; def S.[](x) = x + 63
def S.[](x) = x + 10
p chain.force
class << S
  undef_method :[]
end
begin
  p chain.force
rescue NameError => e
  p e.name
end
def S.[](x) = x + 20
p chain.force
