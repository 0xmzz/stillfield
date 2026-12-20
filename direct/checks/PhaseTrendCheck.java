package dev.stillfield.direct;
public final class PhaseTrendCheck {
 static void check(boolean ok){if(!ok)throw new AssertionError();}
 public static void main(String[] args){
  PhaseTrend t=new PhaseTrend();
  check(t.read(1,"serene",0,78).isEmpty());
  for(int n=1;n<80;n++)t.read(1,"serene",n*1000,71);
  check(t.read(1,"serene",80000,62).startsWith("-16 "));
  check(t.read(1,"return",81000,75).isEmpty());
  check(t.read(1,"hold",82000,83).isEmpty());
  check(t.read(1,"hold",84000,86).startsWith("+3 "));
  check(t.read(2,"hold",85000,67).isEmpty());
  check(t.read(2,"hold",91000,69).isEmpty());
  System.out.println("Phase trend, long quiet, gaps and reset passed");
 }
}
