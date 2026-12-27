/*
 * (lab) Tables by unit type that a Test of Time game needs longer than MGE's
 * 62 (docs/TOT.md).  MGE's records and their places stay as they are; what
 * is past them stands beside, reached by the same [].
 */
#ifndef CIV2_TOT_TABLES_H
#define CIV2_TOT_TABLES_H

/* A city's production is a signed byte, a unit's type a byte: more than 127
   types would need another number for improvements. */
enum { TOT_UNIT_TYPES = 127 };

/* The types of the game: 62, or as many as a ToT RULES.TXT has. */
extern int unit_type_count;

#ifdef __cplusplus
unsigned char &tot_type_count_at(void *table, int type);

/* One of a civ's three counts by unit type (Civ). */
struct TypeCounts {
    unsigned char n[62];
    template <class I> unsigned char &operator[](I type) { return (int)type < 62 ? n[type] : tot_type_count_at(this, (int)type); }
};

/* Sprites or numbers by unit type, HERE of them in MGE's place. */
template <class T, int HERE> T *tot_more_by_type(void *table);
template <class T, int HERE> struct ByType {
    T n[HERE];
    template <class I> T &operator[](I type) { return (int)type < HERE ? n[type] : tot_more_by_type<T, HERE>(this)[(int)type - HERE]; }
};
#endif
#endif
