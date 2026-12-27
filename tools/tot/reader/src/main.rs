// The same text as tot_dump_loaded (src/game/tot.cpp), from ToTEngine's own reader of the file (tot-kit).
use std::io::Write;
fn fnv(p:&[u8])->u32{p.iter().fold(2166136261u32,|h,b|(h^*b as u32).wrapping_mul(16777619))}
fn l1(o:&mut Vec<u8>,s:&str){ for c in s.chars(){o.push(c as u32 as u8)} }
fn main(){
 let a:Vec<String>=std::env::args().collect(); let d=std::fs::read(&a[1]).unwrap(); let s=tot_kit::parse_sav(&d).unwrap();
 let mut o:Vec<u8>=vec![]; let bits=|b:&[u8]|b.to_vec();
 // MGE's loader: a file saved as a scenario (0x40) is one (0x80), and has not been cheated in (0x10)
 let f=s.research_settings.flags; let flags=if f&0x40!=0 {(f|0x80)&!0x50} else {f};
 writeln!(o,"game turn {} year {} difficulty {} barbarians {} alive {} human {} rivals {} units {} cities {} flags {} rules {}",s.turn,s.year,s.difficulty,s.barbarian_level,s.civs_mask,s.human_mask,s.rivals,s.units.len(),s.cities.len(),flags,s.game_flags).unwrap();
 write!(o,"wonders").unwrap(); for w in s.wonders{write!(o," {w}").unwrap()}
 if let (Some(c),Some(j))=(s.calendar,s.objectives) {
 writeln!(o,"\nscenario flags {} increment {} start {} turns {} civ {} {} {} {} {}",s.ai_state.scenario_flags.unwrap(),c.increment,c.start_year,c.maximum_turns,j.protagonist_word,j.decisive_victory,j.marginal_victory,j.marginal_defeat,j.decisive_defeat).unwrap(); } else { writeln!(o).unwrap(); }
 for i in 0..8{ let r=&s.research[i]; let mut t=vec![]; for v in s.diplomacy[i]{t.extend(v.to_le_bytes())}
  write!(o,"civ {} leader {} gold {} gov {} science {} tax {} progress {} target {} acquired {} future {} cities {} reputation {} advances {:08x} attitude {:08x} treaties {:08x}",i,s.ai_state.leader_ids[i],s.treasury[i],s.governments[i],s.science_rates[i],s.tax_rates[i],r.progress,r.target,r.acquired,r.future,s.city_counts[i],s.ai_state.reputation[i],fnv(&s.techs[i]),fnv(&s.ai_state.attitudes[i]),fnv(&t)).unwrap();
  write!(o," region_cities {:08x} region_flags {:08x}",fnv(&s.ai_state.city_landmasses[i][..64]),fnv(&s.ai_state.landmass_flags[i][..64])).unwrap();
  if i>0{let n=&s.civ_names[i-1]; write!(o," ").unwrap(); l1(&mut o,&format!("{}|{}|{}",n.leader,n.plural,n.adjective));} writeln!(o).unwrap(); }
 for (i,u) in s.units.iter().enumerate(){ let ord=match u.orders(){11=>255,12=>11,28=>27,x=>x};
  writeln!(o,"unit {} x {} y {} attr {} type {} owner {} spent {} seen {} damage {} orders {} home {} prev {} next {} there {}",i,u.x() as i16,u.y() as i16,u.attr(),u.type_id(),u.owner()&7,u.moves_spent(),u.visibility(),u.damage(),ord,u.home(),u.stack_prev(),u.stack_next(),(u.id()!=0) as i32).unwrap(); }
 for (i,c) in s.cities.iter().enumerate(){ write!(o,"city {} ",i).unwrap(); l1(&mut o,&c.name());
  write!(o," x {} y {} owner {} size {} first {} flags {} known {} food {} shields {} worked {} specialists {} built",c.x(),c.y(),c.owner(),c.size(),c.original_owner(),c.flags(),c.known_to(),c.food_box() as i16,c.shield_box() as i16,c.worked(),c.specialists()).unwrap();
  let b=bits(&c.buildings()); for k in 1..40usize{ if b[k/8]>>(k%8)&1!=0 && k!=35 {write!(o," {}",if k>35{k-1}else{k}).unwrap()} }
  let m=c.build_item() as i32; let m=if m == -35 {-38} else if m < -35 {m+1} else {m};
  write!(o," making {} routes {}",m,c.route_count()).unwrap(); let (a,b2,g,p)=(c.route_supply(),c.route_demand(),c.route_commodities(),c.route_partners());
  for k in 0..3{write!(o," {}/{}/{}/{}",a[k],b2[k],g[k],p[k]).unwrap()} writeln!(o," science {} tax {} trade {}",c.net_science() as i16,c.net_taxes() as i16,c.gross_trade() as i16).unwrap(); }
 write!(o,"gone").unwrap(); for (i,c) in s.cities.iter().enumerate(){ if c.raw[86..90]==[0;4] {write!(o," {i}").unwrap()} } writeln!(o).unwrap();
 let h=&s.map_header; writeln!(o,"map {} {} {} flat {} seed {}",h.raw[0],h.raw[1],h.raw[2],h.raw[3],h.raw[4] as u16).unwrap();
 let m=&s.maps[0]; let n=h.surface(); for t in 0..n{ let f=&m.tile_fields[6*t..6*t+6]; write!(o,"tile {} {} {} {} {} {} {} seen",t,f[0],f[1],f[2],f[3],f[4],f[5]).unwrap(); for k in 0..7{write!(o," {}",m.visibility[k*n+t]).unwrap()} writeln!(o).unwrap(); }
 for i in 0..64{ let r=&s.landmass_table[40*i..40*i+40]; let w=|a:usize|i16::from_le_bytes([r[a],r[a+1]]); writeln!(o,"region {} {} {} {} bits {:08x}",i,w(0),w(2),w(4),fnv(&r[7..15])).unwrap(); }
 std::fs::write(&a[2],o).unwrap();
}
