module PrivMod
  private
  def my_priv = 42
  attr_reader :priv_attr
end

module ProtMod
  protected
  def my_prot = 13
  attr_reader :prot_attr
end

module PrepMod
  private
  attr_reader :prep_priv
end

class Enumerator
  include PrivMod
  include ProtMod
  prepend PrepMod
end

def call_mp(x) = x.my_priv
def call_pa(x) = x.priv_attr
def call_pr(x) = x.my_prot
def call_pra(x) = x.prot_attr
def call_pp(x) = x.prep_priv

e = [[1].each, 2][ARGV.size]

begin
  p [:priv_def, call_mp(e)]
rescue NoMethodError
  p [:priv_def, :no_method]
end

begin
  p [:priv_attr, call_pa(e)]
rescue NoMethodError
  p [:priv_attr, :no_method]
end

begin
  p [:prot_def, call_pr(e)]
rescue NoMethodError
  p [:prot_def, :no_method]
end

begin
  p [:prot_attr, call_pra(e)]
rescue NoMethodError
  p [:prot_attr, :no_method]
end

begin
  p [:prep_priv, call_pp(e)]
rescue NoMethodError
  p [:prep_priv, :no_method]
end

class Enumerator
  public :my_priv, :priv_attr, :my_prot, :prot_attr
end

module PrepMod
  public :prep_priv
end
