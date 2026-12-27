#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ------------------------------------------------------------------ */
/* Constants                                                          */
/* ------------------------------------------------------------------ */

#define MAX_LINE        512
#define MAX_NAME         60
#define MAX_ADDRESS     100
#define MAX_REASON      120
#define MAX_DISPLAY     80

#define PATIENTS_FILE     "patients.txt"
#define APPOINTMENTS_FILE "appointments.txt"
#define CLAIMS_FILE       "claims.txt"

#define BOOKING_WINDOW_DAYS 30   /* how far ahead a ticket can be booked */

#define SLOT_COUNT 8
static const char *SLOTS[SLOT_COUNT] = {
    "09:00 AM", "09:30 AM", "10:00 AM", "10:30 AM",
    "11:00 AM", "11:30 AM", "12:00 PM", "04:00 PM"
};

#define DEPARTMENT_COUNT 6
static const char *DEPARTMENTS[DEPARTMENT_COUNT] = {
    "General Medicine",
    "Cardiology",
    "Orthopaedics",
    "Paediatrics",
    "Gynaecology",
    "General Surgery"
};

/* Two doctors per department. */
#define DOCTORS_PER_DEPT 2
static const char *DOCTORS[DEPARTMENT_COUNT][DOCTORS_PER_DEPT] = {
    {"Dr. Ram. Sharma",  "Dr. Sita. Patel"},   /* General Medicine */
    {"Dr. Arwin. Mehta",   "Dr. Karan. Nair"},    /* Cardiology       */
    {"Dr. Mehek. Verma",   "Dr. Jyoti. Singh"},   /* Orthopaedics     */
    {"Dr. Pari. Gupta",   "Dr. Loshan. Rao"},     /* Paediatrics      */
    {"Dr. Nyoma. Iyer",    "Dr. Devi. Das"},     /* Gynaecology      */
    {"Dr. Vyom. Kumar",   "Dr. Tosha. Bose"}     /* General Surgery  */
};

#define INSURER_COUNT 7
static const char *INSURERS[INSURER_COUNT] = {
    "Nepal Insurance Limited",
    "National Insurance Company",
    "Rastriya Beema Sansthan",
    "Shikhar Beema Company",
    "Prabhu Beema Company",
    "Private Insurance",
    "No Insurance / Self-Pay"
    "State Insurance Scheme"
};

/* Appointment statuses */
#define ST_BOOKED     "BOOKED"
#define ST_COMPLETED  "COMPLETED"
#define ST_CANCELLED  "CANCELLED"
#define ST_NO_SHOW    "NO_SHOW"

/* Claim statuses */
#define CL_PENDING    "PENDING"
#define CL_APPROVED   "APPROVED"
#define CL_REJECTED   "REJECTED"

/* ------------------------------------------------------------------ */
/* Data structures                                                    */
/* ------------------------------------------------------------------ */

typedef struct {
    int  id;
    char name[MAX_NAME];
    int  age;
    char gender[10];                 /* Male / Female / Other   */
    char phone[20];
    char bloodGroup[6];              /* A+, O-, Unknown ...     */
    char address[MAX_ADDRESS];
    char insuranceProvider[MAX_NAME];
    char policyNumber[30];           /* insurance ID, "-" if none */
    char insuranceExpiry[11];        /* YYYY-MM-DD, "-" if none   */
} Patient;

typedef struct {
    int  id;                         /* ticket / appointment ID */
    int  patientId;
    int  departmentIdx;
    char doctor[MAX_NAME];
    char date[11];                   /* YYYY-MM-DD              */
    int  slotIdx;
    int  tokenNumber;                /* per doctor, per day     */
    char status[12];                 /* BOOKED/COMPLETED/...    */
    char reason[MAX_REASON];
} Appointment;

typedef struct {
    int    id;
    int    appointmentId;
    int    patientId;
    char   provider[MAX_NAME];
    double amountClaimed;
    double amountApproved;
    char   status[12];               /* PENDING/APPROVED/REJECTED */
    char   date[11];                 /* claim date YYYY-MM-DD     */
} Claim;

static Patient     *patients     = NULL;
static int          patientCount = 0, patientCap = 0;

static Appointment *appointments = NULL;
static int          apptCount = 0, apptCap = 0;

static Claim       *claims       = NULL;
static int          claimCount = 0, claimCap = 0;

/* ------------------------------------------------------------------ */
/* Small utilities (standard library only)                            */
/* ------------------------------------------------------------------ */

static void copyStr(char *dest, size_t size, const char *src)
{
    if (size == 0) return;
    snprintf(dest, size, "%s", src ? src : "");
}

static void trimInPlace(char *s)
{
    size_t len, start;

    if (!s) return;
    len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) {
        s[--len] = '\0';
    }
    start = 0;
    while (s[start] && isspace((unsigned char)s[start])) start++;
    if (start > 0) memmove(s, s + start, strlen(s + start) + 1);
}

static int containsChar(const char *s, char c)
{
    return s && strchr(s, c) != NULL;
}

/* Case-insensitive exact compare (strcasecmp is not standard C). */
static int equalIgnoreCase(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == '\0' && *b == '\0';
}

static int containsIgnoreCase(const char *haystack, const char *needle)
{
    size_t hLen, nLen, i, j;

    if (!haystack || !needle || !*needle) return 0;
    hLen = strlen(haystack);
    nLen = strlen(needle);
    if (nLen > hLen) return 0;
    for (i = 0; i + nLen <= hLen; i++) {
        for (j = 0; j < nLen; j++) {
            if (tolower((unsigned char)haystack[i + j]) !=
                tolower((unsigned char)needle[j])) break;
        }
        if (j == nLen) return 1;
    }
    return 0;
}

static void clearScreen(void)
{
#ifdef _WIN32
    system("cls");
#else
    system("clear");
#endif
}

static void pauseScreen(void)
{
    char buf[8];
    printf("\nPress Enter to continue...");
    fflush(stdout);
    if (fgets(buf, sizeof buf, stdin) == NULL) exit(0);
}

/* Split "a|b|c" in place; returns number of fields. */
static int splitPipe(char *line, char *fields[], int maxFields)
{
    int n = 0;
    char *p;

    if (!line || maxFields <= 0) return 0;
    fields[n++] = line;
    for (p = line; *p && n < maxFields; p++) {
        if (*p == '|') {
            *p = '\0';
            fields[n++] = p + 1;
        }
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* Console input helpers (all based on fgets for safety)              */
/* ------------------------------------------------------------------ */

/* Read one line, trim surrounding whitespace. Exits cleanly on EOF. */
static void readLineRaw(const char *prompt, char *dest, size_t size)
{
    if (prompt) {
        printf("%s", prompt);
        fflush(stdout);
    }
    if (fgets(dest, (int)size, stdin) == NULL) {
        printf("\nInput closed. Exiting...\n");
        exit(0);
    }
    trimInPlace(dest);
}

/* Accept an empty answer (used for "press Enter to keep old value"). */
static void readStringAllowEmpty(const char *prompt, char *dest, size_t size)
{
    readLineRaw(prompt, dest, size);
}

/* Keep asking until a non-empty, pipe-free value is entered. */
static void readStringRequired(const char *prompt, char *dest, size_t size)
{
    for (;;) {
        readLineRaw(prompt, dest, size);
        if (dest[0] == '\0') {
            printf("  -> This field cannot be empty. Please try again.\n");
            continue;
        }
        if (containsChar(dest, '|')) {
            printf("  -> Please do not use the '|' character.\n");
            continue;
        }
        return;
    }
}

static int readIntRange(const char *prompt, int minValue, int maxValue)
{
    char buf[64];

    for (;;) {
        char *end = NULL;
        long value;

        readLineRaw(prompt, buf, sizeof buf);
        if (buf[0] == '\0') {
            printf("  -> Please enter a number.\n");
            continue;
        }
        value = strtol(buf, &end, 10);
        if (end == buf || *end != '\0' || value < minValue || value > maxValue) {
            printf("  -> Invalid input. Enter a number between %d and %d.\n",
                   minValue, maxValue);
            continue;
        }
        return (int)value;
    }
}

/* Empty answer keeps old value; returns 1 if a new value was given. */
static int readOptionalInt(const char *prompt, int *out)
{
    char buf[64];
    char *end = NULL;
    long value;

    for (;;) {
        readLineRaw(prompt, buf, sizeof buf);
        if (buf[0] == '\0') return 0;
        value = strtol(buf, &end, 10);
        if (end == buf || *end != '\0' || value < 0 || value > 150) {
            printf("  -> Invalid age. Press Enter to keep the old value.\n");
            continue;
        }
        *out = (int)value;
        return 1;
    }
}

static double readDoubleMin(const char *prompt, double minValue)
{
    char buf[64];

    for (;;) {
        char *end = NULL;
        double value;

        readLineRaw(prompt, buf, sizeof buf);
        if (buf[0] == '\0') {
            printf("  -> Please enter an amount.\n");
            continue;
        }
        value = strtod(buf, &end);
        if (end == buf || *end != '\0' || value <= minValue || value > 10000000.0) {
            printf("  -> Invalid amount. Enter a value greater than %.2f.\n", minValue);
            continue;
        }
        return value;
    }
}

static int askYesNo(const char *prompt)
{
    char buf[16];

    readLineRaw(prompt, buf, sizeof buf);
    return buf[0] == 'Y' || buf[0] == 'y';
}

/* ------------------------------------------------------------------ */
/* Dates (YYYY-MM-DD)                                                 */
/* ------------------------------------------------------------------ */

static int isLeapYear(int year)
{
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

static int daysInMonth(int month, int year)
{
    static const int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (month < 1 || month > 12) return 0;
    if (month == 2 && isLeapYear(year)) return 29;
    return days[month - 1];
}

static int parseDate(const char *s, int *day, int *month, int *year)
{
    int d, m, y;

    if (!s || strlen(s) != 10 || s[4] != '-' || s[7] != '-') return 0;
    if (!isdigit((unsigned char)s[0]) || !isdigit((unsigned char)s[1]) ||
        !isdigit((unsigned char)s[2]) || !isdigit((unsigned char)s[3]) ||
        !isdigit((unsigned char)s[5]) || !isdigit((unsigned char)s[6]) ||
        !isdigit((unsigned char)s[8]) || !isdigit((unsigned char)s[9])) return 0;
    if (sscanf(s, "%4d-%2d-%2d", &y, &m, &d) != 3) return 0;
    if (y < 2000 || y > 2100) return 0;
    if (m < 1 || m > 12) return 0;
    if (d < 1 || d > daysInMonth(m, y)) return 0;
    *day = d; *month = m; *year = y;
    return 1;
}

static int isValidDateStr(const char *s)
{
    int d, m, y;
    return parseDate(s, &d, &m, &y);
}

/* Days since 1970-01-01 (Howard Hinnant's days_from_civil algorithm). */
static long daysFromCivil(int y, int m, int d)
{
    long era, yoe, doy, doe;

    y -= (m <= 2);
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = (long)(y - era * 400);
    doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

/* (a - b) in days. Both must be valid YYYY-MM-DD strings. */
static long dateDiffDays(const char *a, const char *b)
{
    int da, ma, ya, db, mb, yb;

    if (!parseDate(a, &da, &ma, &ya) || !parseDate(b, &db, &mb, &yb)) return 0;
    return daysFromCivil(ya, ma, da) - daysFromCivil(yb, mb, db);
}

static void todayStr(char *dest, size_t size)
{
    time_t now = time(NULL);
    struct tm *lt = localtime(&now);

    if (!lt) {
        copyStr(dest, size, "2000-01-01");
        return;
    }
    snprintf(dest, size, "%04d-%02d-%02d",
             lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday);
}

/* Ask for a date; Enter = today. Keeps asking until a valid date. */
static void readDateOrToday(const char *prompt, char *dest, size_t size)
{
    char buf[32];

    for (;;) {
        readLineRaw(prompt, buf, sizeof buf);
        if (buf[0] == '\0') {
            todayStr(dest, size);
            return;
        }
        if (!isValidDateStr(buf)) {
            printf("  -> Invalid date. Use format YYYY-MM-DD (e.g. 2026-12-27).\n");
            continue;
        }
        copyStr(dest, size, buf);
        return;
    }
}

/* Ask for a booking date: today .. today+BOOKING_WINDOW_DAYS. */
static void readBookingDate(char *dest, size_t size)
{
    char today[11];
    char buf[32];

    todayStr(today, sizeof today);
    for (;;) {
        long diff;

        printf("Enter appointment date (YYYY-MM-DD), today is %s,\n", today);
        printf("booking allowed up to %d days in advance: ", BOOKING_WINDOW_DAYS);
        readLineRaw(NULL, buf, sizeof buf);
        if (!isValidDateStr(buf)) {
            printf("  -> Invalid date. Use format YYYY-MM-DD.\n");
            continue;
        }
        diff = dateDiffDays(buf, today);
        if (diff < 0) {
            printf("  -> Date is in the past. Please choose today or a future date.\n");
            continue;
        }
        if (diff > BOOKING_WINDOW_DAYS) {
            printf("  -> Booking is allowed only %d days in advance.\n",
                   BOOKING_WINDOW_DAYS);
            continue;
        }
        copyStr(dest, size, buf);
        return;
    }
}

/* ------------------------------------------------------------------ */
/* File storage: load all records, rewrite file after every change    */
/* ------------------------------------------------------------------ */

static int ensureCapacity(void **arr, int *cap, int needed, size_t elemSize)
{
    int newCap;
    void *tmp;

    if (*cap >= needed) return 1;
    newCap = (*cap == 0) ? 16 : *cap * 2;
    while (newCap < needed) newCap *= 2;
    tmp = realloc(*arr, (size_t)newCap * elemSize);
    if (!tmp) return 0;
    *arr = tmp;
    *cap = newCap;
    return 1;
}

static void loadPatients(void)
{
    FILE *fp = fopen(PATIENTS_FILE, "r");
    char line[MAX_LINE];

    if (!fp) return; /* first run: no patients yet */
    while (fgets(line, sizeof line, fp)) {
        char *f[12];
        int n;
        Patient p;

        trimInPlace(line);
        if (line[0] == '\0') continue;
        n = splitPipe(line, f, 12);
        if (n < 10) continue;
        memset(&p, 0, sizeof p);
        p.id = atoi(f[0]);
        copyStr(p.name, sizeof p.name, f[1]);
        p.age = atoi(f[2]);
        copyStr(p.gender, sizeof p.gender, f[3]);
        copyStr(p.phone, sizeof p.phone, f[4]);
        copyStr(p.bloodGroup, sizeof p.bloodGroup, f[5]);
        copyStr(p.address, sizeof p.address, f[6]);
        copyStr(p.insuranceProvider, sizeof p.insuranceProvider, f[7]);
        copyStr(p.policyNumber, sizeof p.policyNumber, f[8]);
        copyStr(p.insuranceExpiry, sizeof p.insuranceExpiry, f[9]);
        if (!ensureCapacity((void **)&patients, &patientCap,
                            patientCount + 1, sizeof(Patient))) break;
        patients[patientCount++] = p;
    }
    fclose(fp);
}

static int savePatients(void)
{
    FILE *fp = fopen(PATIENTS_FILE, "w");
    int i;

    if (!fp) return 0;
    for (i = 0; i < patientCount; i++) {
        Patient *p = &patients[i];
        fprintf(fp, "%d|%s|%d|%s|%s|%s|%s|%s|%s|%s\n",
                p->id, p->name, p->age, p->gender, p->phone, p->bloodGroup,
                p->address, p->insuranceProvider, p->policyNumber,
                p->insuranceExpiry);
    }
    fclose(fp);
    return 1;
}

static void loadAppointments(void)
{
    FILE *fp = fopen(APPOINTMENTS_FILE, "r");
    char line[MAX_LINE];

    if (!fp) return;
    while (fgets(line, sizeof line, fp)) {
        char *f[12];
        int n;
        Appointment a;

        trimInPlace(line);
        if (line[0] == '\0') continue;
        n = splitPipe(line, f, 12);
        if (n < 9) continue;
        memset(&a, 0, sizeof a);
        a.id = atoi(f[0]);
        a.patientId = atoi(f[1]);
        a.departmentIdx = atoi(f[2]);
        copyStr(a.doctor, sizeof a.doctor, f[3]);
        copyStr(a.date, sizeof a.date, f[4]);
        a.slotIdx = atoi(f[5]);
        a.tokenNumber = atoi(f[6]);
        copyStr(a.status, sizeof a.status, f[7]);
        copyStr(a.reason, sizeof a.reason, f[8]);
        if (!ensureCapacity((void **)&appointments, &apptCap,
                            apptCount + 1, sizeof(Appointment))) break;
        appointments[apptCount++] = a;
    }
    fclose(fp);
}

static int saveAppointments(void)
{
    FILE *fp = fopen(APPOINTMENTS_FILE, "w");
    int i;

    if (!fp) return 0;
    for (i = 0; i < apptCount; i++) {
        Appointment *a = &appointments[i];
        fprintf(fp, "%d|%d|%d|%s|%s|%d|%d|%s|%s\n",
                a->id, a->patientId, a->departmentIdx, a->doctor, a->date,
                a->slotIdx, a->tokenNumber, a->status, a->reason);
    }
    fclose(fp);
    return 1;
}

static void loadClaims(void)
{
    FILE *fp = fopen(CLAIMS_FILE, "r");
    char line[MAX_LINE];

    if (!fp) return;
    while (fgets(line, sizeof line, fp)) {
        char *f[12];
        int n;
        Claim c;

        trimInPlace(line);
        if (line[0] == '\0') continue;
        n = splitPipe(line, f, 12);
        if (n < 8) continue;
        memset(&c, 0, sizeof c);
        c.id = atoi(f[0]);
        c.appointmentId = atoi(f[1]);
        c.patientId = atoi(f[2]);
        copyStr(c.provider, sizeof c.provider, f[3]);
        c.amountClaimed = strtod(f[4], NULL);
        c.amountApproved = strtod(f[5], NULL);
        copyStr(c.status, sizeof c.status, f[6]);
        copyStr(c.date, sizeof c.date, f[7]);
        if (!ensureCapacity((void **)&claims, &claimCap,
                            claimCount + 1, sizeof(Claim))) break;
        claims[claimCount++] = c;
    }
    fclose(fp);
}

static int saveClaims(void)
{
    FILE *fp = fopen(CLAIMS_FILE, "w");
    int i;

    if (!fp) return 0;
    for (i = 0; i < claimCount; i++) {
        Claim *c = &claims[i];
        fprintf(fp, "%d|%d|%d|%s|%.2f|%.2f|%s|%s\n",
                c->id, c->appointmentId, c->patientId, c->provider,
                c->amountClaimed, c->amountApproved, c->status, c->date);
    }
    fclose(fp);
    return 1;
}

/* ------------------------------------------------------------------ */
/* Lookups                                                            */
/* ------------------------------------------------------------------ */

static int findPatientIdx(int id)
{
    int i;
    for (i = 0; i < patientCount; i++) {
        if (patients[i].id == id) return i;
    }
    return -1;
}

static int findAppointmentIdx(int id)
{
    int i;
    for (i = 0; i < apptCount; i++) {
        if (appointments[i].id == id) return i;
    }
    return -1;
}

static int findClaimIdx(int id)
{
    int i;
    for (i = 0; i < claimCount; i++) {
        if (claims[i].id == id) return i;
    }
    return -1;
}

static int findPatientByPolicy(const char *policy)
{
    int i;
    if (!policy || strcmp(policy, "-") == 0 || policy[0] == '\0') return -1;
    for (i = 0; i < patientCount; i++) {
        if (equalIgnoreCase(patients[i].policyNumber, policy)) return i;
    }
    return -1;
}

static int nextPatientId(void)
{
    int i, maxId = 0;
    for (i = 0; i < patientCount; i++) if (patients[i].id > maxId) maxId = patients[i].id;
    return maxId + 1;
}

static int nextAppointmentId(void)
{
    int i, maxId = 0;
    for (i = 0; i < apptCount; i++) if (appointments[i].id > maxId) maxId = appointments[i].id;
    return maxId + 1;
}

static int nextClaimId(void)
{
    int i, maxId = 0;
    for (i = 0; i < claimCount; i++) if (claims[i].id > maxId) maxId = claims[i].id;
    return maxId + 1;
}

static const char *departmentName(int idx)
{
    if (idx < 0 || idx >= DEPARTMENT_COUNT) return "Unknown";
    return DEPARTMENTS[idx];
}

static const char *slotName(int idx)
{
    if (idx < 0 || idx >= SLOT_COUNT) return "Unknown";
    return SLOTS[idx];
}

/* Next token for a doctor on a date (cancelled tokens are not handed
 * to a different *active* patient, so we use max active token + 1). */
static int nextTokenFor(const char *doctor, const char *date, int excludeApptId)
{
    int i, maxToken = 0;

    for (i = 0; i < apptCount; i++) {
        Appointment *a = &appointments[i];
        if (a->id == excludeApptId) continue;
        if (strcmp(a->doctor, doctor) == 0 && strcmp(a->date, date) == 0 &&
            strcmp(a->status, ST_CANCELLED) != 0) {
            if (a->tokenNumber > maxToken) maxToken = a->tokenNumber;
        }
    }
    return maxToken + 1;
}

/* ------------------------------------------------------------------ */
/* Display helpers                                                    */
/* ------------------------------------------------------------------ */

static void printPatientDetails(const Patient *p)
{
    printf("  Patient ID        : %d\n", p->id);
    printf("  Name              : %s\n", p->name);
    printf("  Age / Gender      : %d / %s%s\n", p->age, p->gender,
           p->age >= 60 ? "  (Senior Citizen - priority)" : "");
    printf("  Phone             : %s\n", p->phone);
    printf("  Blood Group       : %s\n", p->bloodGroup);
    printf("  Address           : %s\n", p->address);
    printf("  Insurance Provider: %s\n", p->insuranceProvider);
    printf("  Policy / Ins. ID  : %s\n", p->policyNumber);
    printf("  Insurance Expiry  : %s\n", p->insuranceExpiry);
}

static void printPatientRow(const Patient *p)
{
    printf("%-5d %-24.24s %-4d %-7.7s %-14.14s %-34.34s %-16.16s %s\n",
           p->id, p->name, p->age, p->gender, p->phone,
           p->insuranceProvider, p->policyNumber, p->insuranceExpiry);
}

static void printAppointmentRow(const Appointment *a)
{
    const Patient *p = NULL;
    int pi = findPatientIdx(a->patientId);
    if (pi >= 0) p = &patients[pi];

    printf("Ticket %-4d Token %-3d %-11s %-9s %-16.16s %-18.18s %-10s %s\n",
           a->id, a->tokenNumber, a->date, slotName(a->slotIdx),
           departmentName(a->departmentIdx), a->doctor, a->status,
           p ? p->name : "(patient removed?)");
}

/* The printable e-ticket handed to the patient at booking time. */
static void printTicket(const Appointment *a)
{
    int pi = findPatientIdx(a->patientId);
    const Patient *p = (pi >= 0) ? &patients[pi] : NULL;

    printf("\n================================================================\n");
    printf("              GOVERNMENT HOSPITAL - APPOINTMENT TICKET\n");
    printf("================================================================\n");
    printf("  Ticket ID    : %d\n", a->id);
    printf("  Token No.    : %d\n", a->tokenNumber);
    printf("  Patient      : %s (ID %d)\n",
           p ? p->name : "(unknown)", a->patientId);
    printf("  Age / Gender : %d / %s%s\n",
           p ? p->age : 0, p ? p->gender : "-", 
           (p && p->age >= 60) ? "  [SENIOR CITIZEN PRIORITY]" : "");
    printf("  Department   : %s\n", departmentName(a->departmentIdx));
    printf("  Doctor       : %s\n", a->doctor);
    printf("  Date         : %s\n", a->date);
    printf("  Time Slot    : %s\n", slotName(a->slotIdx));
    printf("  Reason       : %s\n", a->reason);
    printf("  Status       : %s\n", a->status);
    if (p) {
        printf("  Insurance    : %s / %s (valid till %s)\n",
               p->insuranceProvider, p->policyNumber, p->insuranceExpiry);
    }
    printf("----------------------------------------------------------------\n");
    printf("  IMPORTANT: You do NOT need to queue daily for a ticket.\n");
    printf("  Just come on the date above, 15 minutes early, and show\n");
    printf("  this Ticket ID / Token No. at the help desk.\n");
    printf("================================================================\n");
}

static void printClaimRow(const Claim *c)
{
    int pi = findPatientIdx(c->patientId);
    printf("Claim %-4d Ticket %-4d %-24.24s %-28.28s %10.2f %10.2f %-9s %s\n",
           c->id, c->appointmentId,
           pi >= 0 ? patients[pi].name : "(unknown)", c->provider,
           c->amountClaimed, c->amountApproved, c->status, c->date);
}

/* ------------------------------------------------------------------ */
/* Selection helpers                                                  */
/* ------------------------------------------------------------------ */

static int chooseDepartment(void)
{
    int i, choice;

    printf("\n  Departments:\n");
    for (i = 0; i < DEPARTMENT_COUNT; i++) {
        printf("   %d. %s\n", i + 1, DEPARTMENTS[i]);
    }
    choice = readIntRange("  Select department: ", 1, DEPARTMENT_COUNT);
    return choice - 1;
}

static int chooseDoctor(int deptIdx)
{
    int i, choice;

    printf("\n  Doctors in %s:\n", DEPARTMENTS[deptIdx]);
    for (i = 0; i < DOCTORS_PER_DEPT; i++) {
        printf("   %d. %s\n", i + 1, DOCTORS[deptIdx][i]);
    }
    choice = readIntRange("  Select doctor: ", 1, DOCTORS_PER_DEPT);
    return choice - 1;
}

static int chooseSlot(void)
{
    int i, choice;

    printf("\n  Time slots:\n");
    for (i = 0; i < SLOT_COUNT; i++) {
        printf("   %d. %s\n", i + 1, SLOTS[i]);
    }
    choice = readIntRange("  Select time slot: ", 1, SLOT_COUNT);
    return choice - 1;
}

static void chooseInsuranceProvider(char *dest, size_t size)
{
    int i, choice;

    printf("\n  Insurance providers:\n");
    for (i = 0; i < INSURER_COUNT; i++) {
        printf("   %d. %s\n", i + 1, INSURERS[i]);
    }
    printf("   %d. Other (type your own)\n", INSURER_COUNT + 1);
    choice = readIntRange("  Select insurance provider: ", 1, INSURER_COUNT + 1);
    if (choice <= INSURER_COUNT) {
        copyStr(dest, size, INSURERS[choice - 1]);
    } else {
        readStringRequired("  Enter provider name: ", dest, size);
    }
}

static void chooseGender(char *dest, size_t size)
{
    int choice;

    printf("\n  Gender: 1. Male  2. Female  3. Other\n");
    choice = readIntRange("  Select gender: ", 1, 3);
    copyStr(dest, size, choice == 1 ? "Male" : (choice == 2 ? "Female" : "Other"));
}

static void chooseBloodGroup(char *dest, size_t size)
{
    static const char *groups[] = {
        "A+", "A-", "B+", "B-", "O+", "O-", "AB+", "AB-", "Unknown"
    };
    int i, choice;

    printf("\n  Blood groups:\n");
    for (i = 0; i < 9; i++) printf("   %d. %s\n", i + 1, groups[i]);
    choice = readIntRange("  Select blood group: ", 1, 9);
    copyStr(dest, size, groups[choice - 1]);
}

/* Phone: digits, '+' and spaces only, at least 7 digits. */
static int isValidPhone(const char *s)
{
    int digits = 0;
    size_t i;

    if (!s || s[0] == '\0') return 0;
    for (i = 0; s[i]; i++) {
        if (isdigit((unsigned char)s[i])) digits++;
        else if (s[i] == '+' || s[i] == '-' || s[i] == ' ') { /* allowed */ }
        else return 0;
    }
    return digits >= 7;
}

static void readPhone(const char *prompt, char *dest, size_t size)
{
    for (;;) {
        readLineRaw(prompt, dest, size);
        if (isValidPhone(dest)) return;
        printf("  -> Invalid phone. Enter digits (at least 7), '+' if needed.\n");
    }
}

/* ------------------------------------------------------------------ */
/* 1. Patient management                                              */
/* ------------------------------------------------------------------ */

static void registerPatient(void)
{
    Patient p;
    char buf[MAX_LINE];
    char today[11];
    int dupIdx;

    memset(&p, 0, sizeof p);
    printf("\n--- Register New Patient ---");
    printf("\n(Registered once; the record is kept for every future visit.)\n");

    readStringRequired("\nName: ", p.name, sizeof p.name);
    p.age = readIntRange("Age: ", 0, 120);
    chooseGender(p.gender, sizeof p.gender);
    readPhone("Phone: ", p.phone, sizeof p.phone);
    chooseBloodGroup(p.bloodGroup, sizeof p.bloodGroup);
    readStringRequired("Address (City/Area): ", p.address, sizeof p.address);
    chooseInsuranceProvider(p.insuranceProvider, sizeof p.insuranceProvider);

    if (equalIgnoreCase(p.insuranceProvider, "No Insurance / Self-Pay")) {
        copyStr(p.policyNumber, sizeof p.policyNumber, "-");
        copyStr(p.insuranceExpiry, sizeof p.insuranceExpiry, "-");
        printf("  -> No insurance: recorded as Self-Pay.\n");
    } else {
        readStringRequired("Insurance Policy / ID Number: ",
                           p.policyNumber, sizeof p.policyNumber);
        for (;;) {
            readLineRaw("Insurance expiry date (YYYY-MM-DD): ",
                        buf, sizeof buf);
            if (isValidDateStr(buf)) break;
            printf("  -> Invalid date. Use YYYY-MM-DD.\n");
        }
        copyStr(p.insuranceExpiry, sizeof p.insuranceExpiry, buf);

        dupIdx = findPatientByPolicy(p.policyNumber);
        if (dupIdx >= 0) {
            printf("\n  WARNING: Policy %s is already registered to:\n",
                   p.policyNumber);
            printf("  Patient ID %d - %s\n",
                   patients[dupIdx].id, patients[dupIdx].name);
            if (!askYesNo("  Continue registering a different patient "
                          "with the same policy? (y/n): ")) {
                printf("  Registration cancelled.\n");
                return;
            }
        }
        todayStr(today, sizeof today);
        if (dateDiffDays(p.insuranceExpiry, today) < 0) {
            printf("  NOTE: This insurance is already EXPIRED (expired %s).\n",
                   p.insuranceExpiry);
        }
    }

    if (!ensureCapacity((void **)&patients, &patientCap,
                        patientCount + 1, sizeof(Patient))) {
        printf("  -> Error: out of memory.\n");
        return;
    }
    p.id = nextPatientId();
    patients[patientCount++] = p;

    if (!savePatients()) {
        printf("  -> Error: could not save to %s\n", PATIENTS_FILE);
        return;
    }
    printf("\nPatient registered successfully!\n");
    printPatientDetails(&patients[patientCount - 1]);
}

static void listPatients(void)
{
    int i;

    printf("\n--- All Registered Patients (%d) ---\n", patientCount);
    if (patientCount == 0) {
        printf("No patients registered yet.\n");
        return;
    }
    printf("%-5s %-24s %-4s %-7s %-14s %-34s %-16s %s\n",
           "ID", "Name", "Age", "Gender", "Phone", "Insurance", "Policy", "Expiry");
    printf("----------------------------------------------------------------"
           "----------------------------------------------\n");
    for (i = 0; i < patientCount; i++) printPatientRow(&patients[i]);
}

static void searchPatients(void)
{
    int choice, i, found = 0;
    char query[MAX_LINE];
    int id;

    printf("\nSearch patient by:\n");
    printf("  1. Patient ID\n");
    printf("  2. Insurance / Policy Number\n");
    printf("  3. Phone Number\n");
    printf("  4. Name (part of the name)\n");
    choice = readIntRange("Select option: ", 1, 4);

    if (choice == 1) {
        id = readIntRange("Enter Patient ID: ", 1, INT_MAX);
        i = findPatientIdx(id);
        if (i < 0) {
            printf("No patient found with ID %d.\n", id);
            return;
        }
        printf("\n");
        printPatientDetails(&patients[i]);
        return;
    }

    if (choice == 2) {
        readStringRequired("Enter Policy / Insurance ID: ",
                           query, sizeof query);
        for (i = 0; i < patientCount; i++) {
            if (equalIgnoreCase(patients[i].policyNumber, query)) {
                printf("\n");
                printPatientDetails(&patients[i]);
                found++;
            }
        }
    } else if (choice == 3) {
        readStringRequired("Enter Phone Number: ", query, sizeof query);
        for (i = 0; i < patientCount; i++) {
            if (strcmp(patients[i].phone, query) == 0) {
                printf("\n");
                printPatientDetails(&patients[i]);
                found++;
            }
        }
    } else {
        readStringRequired("Enter part of the name: ", query, sizeof query);
        for (i = 0; i < patientCount; i++) {
            if (containsIgnoreCase(patients[i].name, query)) {
                printf("\n");
                printPatientDetails(&patients[i]);
                found++;
            }
        }
    }
    if (!found) printf("No patient found for \"%s\".\n", query);
}

static void updatePatient(void)
{
    int id, idx, newAge;
    char buf[MAX_LINE];
    Patient *p;

    printf("\n--- Update Patient ---");
    id = readIntRange("Enter Patient ID to update: ", 1, INT_MAX);
    idx = findPatientIdx(id);
    if (idx < 0) {
        printf("No patient found with ID %d.\n", id);
        return;
    }
    p = &patients[idx];
    printf("\nCurrent details (press Enter on any field to keep it):\n");
    printPatientDetails(p);
    printf("\n");

    readStringAllowEmpty("Name [keep]: ", buf, sizeof buf);
    if (buf[0]) {
        if (containsChar(buf, '|')) printf("  -> '|' not allowed, name unchanged.\n");
        else copyStr(p->name, sizeof p->name, buf);
    }
    if (readOptionalInt("Age [keep]: ", &newAge)) p->age = newAge;

    for (;;) {
        readStringAllowEmpty("Phone [keep]: ", buf, sizeof buf);
        if (buf[0] == '\0') break;
        if (isValidPhone(buf)) {
            copyStr(p->phone, sizeof p->phone, buf);
            break;
        }
        printf("  -> Invalid phone. Press Enter to keep the old value.\n");
    }

    readStringAllowEmpty("Address [keep]: ", buf, sizeof buf);
    if (buf[0] && !containsChar(buf, '|')) copyStr(p->address, sizeof p->address, buf);

    printf("\nInsurance (press Enter to keep provider %s):\n",
           p->insuranceProvider);
    readStringAllowEmpty("New provider [keep]: ", buf, sizeof buf);
    if (buf[0] && !containsChar(buf, '|')) {
        copyStr(p->insuranceProvider, sizeof p->insuranceProvider, buf);
    }

    readStringAllowEmpty("Policy / Insurance ID [keep]: ", buf, sizeof buf);
    if (buf[0] && !containsChar(buf, '|')) {
        int dup = findPatientByPolicy(buf);
        if (dup >= 0 && dup != idx) {
            printf("  -> Policy already belongs to Patient ID %d (%s). "
                   "Policy unchanged.\n", patients[dup].id, patients[dup].name);
        } else {
            copyStr(p->policyNumber, sizeof p->policyNumber, buf);
        }
    }

    for (;;) {
        readStringAllowEmpty("Insurance expiry YYYY-MM-DD [keep]: ",
                             buf, sizeof buf);
        if (buf[0] == '\0') break;
        if (isValidDateStr(buf) || strcmp(buf, "-") == 0) {
            copyStr(p->insuranceExpiry, sizeof p->insuranceExpiry, buf);
            break;
        }
        printf("  -> Invalid date. Press Enter to keep the old value.\n");
    }

    if (!savePatients()) {
        printf("  -> Error: could not save to %s\n", PATIENTS_FILE);
        return;
    }
    printf("\nPatient updated successfully:\n");
    printPatientDetails(p);
}

static int apptCompareIdx(const void *pa, const void *pb)
{
    const Appointment *a = &appointments[*(const int *)pa];
    const Appointment *b = &appointments[*(const int *)pb];
    int c = strcmp(a->date, b->date);

    if (c != 0) return c;
    if (a->tokenNumber != b->tokenNumber) return a->tokenNumber - b->tokenNumber;
    return a->id - b->id;
}

/* Full history - the record that was missing in the paper system. */
static void showPatientHistory(void)
{
    int id, idx, i, *list, n = 0, k;

    printf("\n--- Patient History ---");
    id = readIntRange("Enter Patient ID: ", 1, INT_MAX);
    idx = findPatientIdx(id);
    if (idx < 0) {
        printf("No patient found with ID %d.\n", id);
        return;
    }
    printf("\n");
    printPatientDetails(&patients[idx]);

    list = malloc(sizeof(int) * (size_t)(apptCount > 0 ? apptCount : 1));
    if (!list) { printf("Out of memory.\n"); return; }
    for (i = 0; i < apptCount; i++) {
        if (appointments[i].patientId == id) list[n++] = i;
    }
    qsort(list, (size_t)n, sizeof(int), apptCompareIdx);

    printf("\n  Appointments / Tickets (%d):\n", n);
    if (n == 0) printf("    No appointments booked yet.\n");
    for (k = 0; k < n; k++) {
        Appointment *a = &appointments[list[k]];
        printf("    Ticket %-4d %s %-9s Token %-3d %-9s %s - %s\n",
               a->id, a->date, slotName(a->slotIdx), a->tokenNumber,
               a->status, departmentName(a->departmentIdx), a->reason);
    }
    free(list);

    printf("\n  Insurance Claims:\n");
    n = 0;
    for (i = 0; i < claimCount; i++) {
        if (claims[i].patientId == id) {
            printClaimRow(&claims[i]);
            n++;
        }
    }
    if (n == 0) printf("    No claims filed yet.\n");
}

static void patientMenu(void)
{
    int choice;

    for (;;) {
        clearScreen();
        printf("============================================================\n");
        printf("  PATIENT MANAGEMENT  -  register once, record is kept\n");
        printf("============================================================\n");
        printf("  1. Register new patient (with insurance details)\n");
        printf("  2. Search patient (ID / Policy No. / Phone / Name)\n");
        printf("  3. View patient history (all visits + claims)\n");
        printf("  4. Update patient / insurance details\n");
        printf("  5. List all patients\n");
        printf("  0. Back to main menu\n");
        choice = readIntRange("\nSelect option: ", 0, 5);
        if (choice == 0) return;

        switch (choice) {
            case 1: registerPatient(); break;
            case 2: searchPatients(); break;
            case 3: showPatientHistory(); break;
            case 4: updatePatient(); break;
            case 5: listPatients(); break;
        }
        pauseScreen();
    }
}

/* ------------------------------------------------------------------ */
/* 2. Appointment / ticket management                                 */
/* ------------------------------------------------------------------ */

/* Returns index of an existing BOOKED appointment for the same
 * patient + date + department, or -1. Prevents duplicate daily tickets. */
static int findDuplicateBooking(int patientId, const char *date,
                                int deptIdx, int excludeApptId)
{
    int i;
    for (i = 0; i < apptCount; i++) {
        Appointment *a = &appointments[i];
        if (a->id == excludeApptId) continue;
        if (a->patientId == patientId && strcmp(a->date, date) == 0 &&
            a->departmentIdx == deptIdx &&
            strcmp(a->status, ST_BOOKED) == 0) {
            return i;
        }
    }
    return -1;
}

static void bookAppointment(void)
{
    Appointment a;
    Patient *p;
    int patientId, pi, deptIdx, docIdx, dup;
    char today[11];

    memset(&a, 0, sizeof a);
    printf("\n--- Book Appointment / Advance Ticket ---");
    printf("\nBook up to %d days ahead - no daily queue needed.\n",
           BOOKING_WINDOW_DAYS);

    patientId = readIntRange("Enter Patient ID: ", 1, INT_MAX);
    pi = findPatientIdx(patientId);
    if (pi < 0) {
        printf("No patient found with ID %d. Register the patient first "
               "(Patient Management -> 1).\n", patientId);
        return;
    }
    p = &patients[pi];
    printf("\nPatient: %s, Age %d, %s\n", p->name, p->age, p->gender);
    printf("Insurance: %s / %s (expiry %s)\n",
           p->insuranceProvider, p->policyNumber, p->insuranceExpiry);

    todayStr(today, sizeof today);
    if (strcmp(p->insuranceExpiry, "-") != 0) {
        long left = dateDiffDays(p->insuranceExpiry, today);
        if (left < 0) {
            printf("\n  WARNING: Insurance EXPIRED on %s.\n", p->insuranceExpiry);
            if (!askYesNo("  Continue booking as self-pay? (y/n): ")) {
                printf("  Booking cancelled.\n");
                return;
            }
        } else if (left <= 30) {
            printf("\n  NOTE: Insurance expires in %ld day(s) (%s). "
                   "Please renew soon.\n", left, p->insuranceExpiry);
        }
    }

    deptIdx = chooseDepartment();
    docIdx = chooseDoctor(deptIdx);
    readBookingDate(a.date, sizeof a.date);

    dup = findDuplicateBooking(patientId, a.date, deptIdx, -1);
    if (dup >= 0) {
        printf("\n  This patient already has Ticket %d (Token %d, %s, %s) "
               "on %s.\n  Duplicate booking is not allowed - use "
               "Reschedule instead.\n",
               appointments[dup].id, appointments[dup].tokenNumber,
               appointments[dup].doctor, slotName(appointments[dup].slotIdx),
               a.date);
        return;
    }

    a.slotIdx = chooseSlot();
    readStringRequired("Reason for visit (symptoms/problem): ",
                       a.reason, sizeof a.reason);

    a.id = nextAppointmentId();
    a.patientId = patientId;
    a.departmentIdx = deptIdx;
    copyStr(a.doctor, sizeof a.doctor, DOCTORS[deptIdx][docIdx]);
    a.tokenNumber = nextTokenFor(a.doctor, a.date, -1);
    copyStr(a.status, sizeof a.status, ST_BOOKED);

    if (!ensureCapacity((void **)&appointments, &apptCap,
                        apptCount + 1, sizeof(Appointment))) {
        printf("  -> Error: out of memory.\n");
        return;
    }
    appointments[apptCount++] = a;

    if (!saveAppointments()) {
        printf("  -> Error: could not save to %s\n", APPOINTMENTS_FILE);
        return;
    }
    printf("\nAppointment booked successfully!");
    printTicket(&appointments[apptCount - 1]);
}

static void viewAppointment(void)
{
    int id, idx;

    printf("\n--- View Appointment by Ticket ID ---");
    id = readIntRange("Enter Ticket / Appointment ID: ", 1, INT_MAX);
    idx = findAppointmentIdx(id);
    if (idx < 0) {
        printf("No appointment found with ID %d.\n", id);
        return;
    }
    printTicket(&appointments[idx]);
}

static void cancelAppointment(void)
{
    int id, idx;
    Appointment *a;

    printf("\n--- Cancel Appointment ---");
    id = readIntRange("Enter Ticket ID to cancel: ", 1, INT_MAX);
    idx = findAppointmentIdx(id);
    if (idx < 0) {
        printf("No appointment found with ID %d.\n", id);
        return;
    }
    a = &appointments[idx];
    if (strcmp(a->status, ST_CANCELLED) == 0) {
        printf("Ticket %d is already cancelled.\n", id);
        return;
    }
    printAppointmentRow(a);
    if (!askYesNo("Cancel this appointment? (y/n): ")) {
        printf("Cancelled operation.\n");
        return;
    }
    copyStr(a->status, sizeof a->status, ST_CANCELLED);
    if (!saveAppointments()) {
        printf("  -> Error: could not save.\n");
        return;
    }
    printf("Appointment Ticket %d cancelled. The slot/token can be "
           "re-booked by the patient.\n", id);
}

static void rescheduleAppointment(void)
{
    int id, idx, dup;
    Appointment *a;
    char newDate[11];
    int newSlot;

    printf("\n--- Reschedule Appointment ---");
    id = readIntRange("Enter Ticket ID to reschedule: ", 1, INT_MAX);
    idx = findAppointmentIdx(id);
    if (idx < 0) {
        printf("No appointment found with ID %d.\n", id);
        return;
    }
    a = &appointments[idx];
    if (strcmp(a->status, ST_BOOKED) != 0) {
        printf("Only BOOKED appointments can be rescheduled "
               "(current status: %s).\n", a->status);
        return;
    }
    printAppointmentRow(a);
    readBookingDate(newDate, sizeof newDate);

    dup = findDuplicateBooking(a->patientId, newDate, a->departmentIdx, id);
    if (dup >= 0) {
        printf("Patient already has Ticket %d on %s in this department. "
               "Reschedule cancelled.\n", appointments[dup].id, newDate);
        return;
    }

    newSlot = chooseSlot();
    copyStr(a->date, sizeof a->date, newDate);
    a->slotIdx = newSlot;
    a->tokenNumber = nextTokenFor(a->doctor, a->date, id);

    if (!saveAppointments()) {
        printf("  -> Error: could not save.\n");
        return;
    }
    printf("\nAppointment rescheduled. New ticket details:");
    printTicket(a);
}

/* Desk action: mark a booked patient as visited / absent. */
static void updateAppointmentStatus(void)
{
    int id, idx, choice;
    Appointment *a;

    printf("\n--- Mark Visit Result (at the hospital desk) ---");
    id = readIntRange("Enter Ticket ID: ", 1, INT_MAX);
    idx = findAppointmentIdx(id);
    if (idx < 0) {
        printf("No appointment found with ID %d.\n", id);
        return;
    }
    a = &appointments[idx];
    if (strcmp(a->status, ST_BOOKED) != 0) {
        printf("Ticket %d is already %s and cannot be changed here.\n",
               id, a->status);
        return;
    }
    printAppointmentRow(a);
    printf("\n  1. Patient visited  -> COMPLETED (claim can be filed)\n");
    printf("  2. Patient did not come -> NO_SHOW\n");
    printf("  0. Back\n");
    choice = readIntRange("Select option: ", 0, 2);
    if (choice == 0) return;

    copyStr(a->status, sizeof a->status,
            choice == 1 ? ST_COMPLETED : ST_NO_SHOW);
    if (!saveAppointments()) {
        printf("  -> Error: could not save.\n");
        return;
    }
    printf("Ticket %d marked as %s.\n", id, a->status);
}

/* Today's (or any date's) token queue - replaces the physical line. */
static void showDailyQueue(void)
{
    char date[11];
    int dept, doc, token, maxToken;
    int totalBooked = 0, totalCompleted = 0;
    /* Upper bound for token scan: number of appointments is enough. */

    printf("\n--- Daily Token Queue ---");
    readDateOrToday("Enter date (YYYY-MM-DD, Enter = today): ",
                    date, sizeof date);
    printf("\nQueue for %s:\n", date);

    for (dept = 0; dept < DEPARTMENT_COUNT; dept++) {
        for (doc = 0; doc < DOCTORS_PER_DEPT; doc++) {
            const char *doctor = DOCTORS[dept][doc];
            int position = 0, hasBooked = 0, i;

            maxToken = 0;
            for (i = 0; i < apptCount; i++) {
                Appointment *a = &appointments[i];
                if (strcmp(a->doctor, doctor) == 0 &&
                    strcmp(a->date, date) == 0 &&
                    strcmp(a->status, ST_BOOKED) == 0 &&
                    a->tokenNumber > maxToken) {
                    maxToken = a->tokenNumber;
                }
            }
            if (maxToken == 0) continue;

            printf("\n  %s - %s:\n", DEPARTMENTS[dept], doctor);
            printf("    Pos  Token  Ticket  Slot      Patient (Age)      Status\n");
            for (token = 1; token <= maxToken; token++) {
                for (i = 0; i < apptCount; i++) {
                    Appointment *a = &appointments[i];
                    if (strcmp(a->doctor, doctor) == 0 &&
                        strcmp(a->date, date) == 0 &&
                        strcmp(a->status, ST_BOOKED) == 0 &&
                        a->tokenNumber == token) {
                        int pi = findPatientIdx(a->patientId);
                        position++;
                        hasBooked = 1;
                        printf("    %-4d %-6d %-7d %-9s %-18.18s (%3d)%s\n",
                               position, a->tokenNumber, a->id,
                               slotName(a->slotIdx),
                               pi >= 0 ? patients[pi].name : "(unknown)",
                               pi >= 0 ? patients[pi].age : 0,
                               (pi >= 0 && patients[pi].age >= 60) ? " *SR" : "");
                        break;
                    }
                }
            }
            if (hasBooked) totalBooked += position;
        }
    }

    /* Completed / no-show counts for the same date. */
    {
        int i;
        for (i = 0; i < apptCount; i++) {
            if (strcmp(appointments[i].date, date) == 0 &&
                strcmp(appointments[i].status, ST_COMPLETED) == 0) {
                totalCompleted++;
            }
        }
    }

    printf("\n  Waiting (BOOKED): %d   Completed: %d\n", totalBooked, totalCompleted);
    printf("  *SR = Senior Citizen (age 60+) - give priority.\n");
}

static void listUpcomingAppointments(void)
{
    char today[11];
    int *list, n = 0, i, k;

    todayStr(today, sizeof today);
    printf("\n--- Upcoming Booked Appointments (from %s) ---\n", today);

    list = malloc(sizeof(int) * (size_t)(apptCount > 0 ? apptCount : 1));
    if (!list) { printf("Out of memory.\n"); return; }
    for (i = 0; i < apptCount; i++) {
        if (strcmp(appointments[i].status, ST_BOOKED) == 0 &&
            strcmp(appointments[i].date, today) >= 0) {
            list[n++] = i;
        }
    }
    qsort(list, (size_t)n, sizeof(int), apptCompareIdx);

    if (n == 0) printf("No upcoming appointments.\n");
    for (k = 0; k < n; k++) printAppointmentRow(&appointments[list[k]]);
    free(list);
    printf("Total upcoming: %d\n", n);
}

static void appointmentMenu(void)
{
    int choice;

    for (;;) {
        clearScreen();
        printf("============================================================\n");
        printf("  APPOINTMENTS / TICKETS  -  book ahead, skip the daily line\n");
        printf("============================================================\n");
        printf("  1. Book appointment (advance e-ticket, up to 30 days)\n");
        printf("  2. View ticket by Ticket ID\n");
        printf("  3. Cancel appointment\n");
        printf("  4. Reschedule appointment\n");
        printf("  5. Mark visited / no-show (hospital desk)\n");
        printf("  6. Today's token queue (by doctor)\n");
        printf("  7. List upcoming appointments\n");
        printf("  0. Back to main menu\n");
        choice = readIntRange("\nSelect option: ", 0, 7);
        if (choice == 0) return;

        switch (choice) {
            case 1: bookAppointment(); break;
            case 2: viewAppointment(); break;
            case 3: cancelAppointment(); break;
            case 4: rescheduleAppointment(); break;
            case 5: updateAppointmentStatus(); break;
            case 6: showDailyQueue(); break;
            case 7: listUpcomingAppointments(); break;
        }
        pauseScreen();
    }
}

/* ------------------------------------------------------------------ */
/* 3. Insurance claims                                                */
/* ------------------------------------------------------------------ */

static void createClaim(void)
{
    Claim c;
    int apptId, idx, i;
    Appointment *a;
    Patient *p;

    memset(&c, 0, sizeof c);
    printf("\n--- File Insurance Claim ---");
    printf("\n(A claim is filed after a COMPLETED visit.)\n");

    apptId = readIntRange("Enter Ticket / Appointment ID: ", 1, INT_MAX);
    idx = findAppointmentIdx(apptId);
    if (idx < 0) {
        printf("No appointment found with ID %d.\n", apptId);
        return;
    }
    a = &appointments[idx];
    if (strcmp(a->status, ST_COMPLETED) != 0) {
        printf("Ticket %d is %s. First mark it COMPLETED from "
               "Appointments -> 5.\n", apptId, a->status);
        return;
    }
    for (i = 0; i < claimCount; i++) {
        if (claims[i].appointmentId == apptId) {
            printf("A claim (ID %d, %s) already exists for Ticket %d.\n",
                   claims[i].id, claims[i].status, apptId);
            return;
        }
    }

    c.appointmentId = apptId;
    c.patientId = a->patientId;
    if (findPatientIdx(a->patientId) >= 0) {
        p = &patients[findPatientIdx(a->patientId)];
        copyStr(c.provider, sizeof c.provider, p->insuranceProvider);
        printf("\nPatient: %s   Insurance: %s / %s\n",
               p->name, p->insuranceProvider, p->policyNumber);
    } else {
        readStringRequired("Insurance provider: ", c.provider, sizeof c.provider);
    }

    c.amountClaimed = readDoubleMin("Amount claimed (Rs.): ", 0.0);
    c.amountApproved = 0.0;
    copyStr(c.status, sizeof c.status, CL_PENDING);
    todayStr(c.date, sizeof c.date);
    c.id = nextClaimId();

    if (!ensureCapacity((void **)&claims, &claimCap,
                        claimCount + 1, sizeof(Claim))) {
        printf("  -> Error: out of memory.\n");
        return;
    }
    claims[claimCount++] = c;

    if (!saveClaims()) {
        printf("  -> Error: could not save to %s\n", CLAIMS_FILE);
        return;
    }
    printf("\nClaim filed successfully (status PENDING):\n");
    printClaimRow(&claims[claimCount - 1]);
}

static void updateClaim(void)
{
    int id, idx, choice;
    Claim *c;
    double approved;

    printf("\n--- Update Claim Status (Insurance Desk) ---");
    id = readIntRange("Enter Claim ID: ", 1, INT_MAX);
    idx = findClaimIdx(id);
    if (idx < 0) {
        printf("No claim found with ID %d.\n", id);
        return;
    }
    c = &claims[idx];
    printClaimRow(c);
    if (strcmp(c->status, CL_PENDING) != 0) {
        printf("This claim is already %s.\n", c->status);
        return;
    }
    printf("\n  1. APPROVE claim\n");
    printf("  2. REJECT claim\n");
    printf("  0. Back\n");
    choice = readIntRange("Select option: ", 0, 2);
    if (choice == 0) return;

    if (choice == 1) {
        approved = readDoubleMin("Approved amount (Rs.): ", 0.0);
        if (approved > c->amountClaimed) {
            printf("  Approved amount cannot exceed claimed amount (%.2f).\n",
                   c->amountClaimed);
            return;
        }
        c->amountApproved = approved;
        copyStr(c->status, sizeof c->status, CL_APPROVED);
    } else {
        c->amountApproved = 0.0;
        copyStr(c->status, sizeof c->status, CL_REJECTED);
    }

    if (!saveClaims()) {
        printf("  -> Error: could not save.\n");
        return;
    }
    printf("Claim %d updated:\n", id);
    printClaimRow(c);
}

static void listClaims(void)
{
    int choice, i, count = 0;
    const char *filter = NULL;

    printf("\n--- Insurance Claims ---\n");
    printf("  Show: 1. All  2. PENDING  3. APPROVED  4. REJECTED\n");
    choice = readIntRange("Select option: ", 1, 4);
    if (choice == 2) filter = CL_PENDING;
    else if (choice == 3) filter = CL_APPROVED;
    else if (choice == 4) filter = CL_REJECTED;

    printf("\nClaim Ticket Patient               Provider                       Claimed   Approved Status    Date\n");
    for (i = 0; i < claimCount; i++) {
        if (filter && strcmp(claims[i].status, filter) != 0) continue;
        printClaimRow(&claims[i]);
        count++;
    }
    if (count == 0) printf("No claims found.\n");
    else printf("Total shown: %d\n", count);
}

static void insuranceMenu(void)
{
    int choice;

    for (;;) {
        clearScreen();
        printf("============================================================\n");
        printf("  INSURANCE CLAIMS\n");
        printf("============================================================\n");
        printf("  1. File claim for a completed visit\n");
        printf("  2. Approve / reject a pending claim\n");
        printf("  3. List claims (All / Pending / Approved / Rejected)\n");
        printf("  0. Back to main menu\n");
        choice = readIntRange("\nSelect option: ", 0, 3);
        if (choice == 0) return;

        switch (choice) {
            case 1: createClaim(); break;
            case 2: updateClaim(); break;
            case 3: listClaims(); break;
        }
        pauseScreen();
    }
}

/* ------------------------------------------------------------------ */
/* 4. Reports                                                         */
/* ------------------------------------------------------------------ */

static void dailyReport(void)
{
    char date[11];
    int i, dept;
    int booked = 0, completed = 0, cancelled = 0, noShow = 0, total = 0;

    printf("\n--- Daily Summary Report ---");
    readDateOrToday("Enter date (YYYY-MM-DD, Enter = today): ",
                    date, sizeof date);

    for (i = 0; i < apptCount; i++) {
        Appointment *a = &appointments[i];
        if (strcmp(a->date, date) != 0) continue;
        total++;
        if (strcmp(a->status, ST_BOOKED) == 0) booked++;
        else if (strcmp(a->status, ST_COMPLETED) == 0) completed++;
        else if (strcmp(a->status, ST_CANCELLED) == 0) cancelled++;
        else if (strcmp(a->status, ST_NO_SHOW) == 0) noShow++;
    }

    printf("\nReport for %s:\n", date);
    printf("  Total appointments : %d\n", total);
    printf("  Booked (waiting)   : %d\n", booked);
    printf("  Completed          : %d\n", completed);
    printf("  Cancelled          : %d\n", cancelled);
    printf("  No-show            : %d\n", noShow);

    printf("\n  Department-wise:\n");
    printf("  %-22s %8s %10s %10s\n", "Department", "Booked", "Completed", "Cancelled");
    for (dept = 0; dept < DEPARTMENT_COUNT; dept++) {
        int b = 0, c = 0, x = 0;
        for (i = 0; i < apptCount; i++) {
            Appointment *a = &appointments[i];
            if (a->departmentIdx != dept || strcmp(a->date, date) != 0) continue;
            if (strcmp(a->status, ST_BOOKED) == 0) b++;
            else if (strcmp(a->status, ST_COMPLETED) == 0) c++;
            else if (strcmp(a->status, ST_CANCELLED) == 0) x++;
        }
        printf("  %-22s %8d %10d %10d\n", DEPARTMENTS[dept], b, c, x);
    }
}

static void insuranceExpiryReport(void)
{
    char today[11];
    int i, expired = 0, expiring = 0;

    todayStr(today, sizeof today);
    printf("\n--- Insurance Expiry Report (today: %s) ---\n", today);

    printf("\n  EXPIRED insurance:\n");
    for (i = 0; i < patientCount; i++) {
        Patient *p = &patients[i];
        if (strcmp(p->insuranceExpiry, "-") == 0) continue;
        if (dateDiffDays(p->insuranceExpiry, today) < 0) {
            printf("  ID %-4d %-24.24s %-16.16s expired %s\n",
                   p->id, p->name, p->policyNumber, p->insuranceExpiry);
            expired++;
        }
    }
    if (expired == 0) printf("  None.\n");

    printf("\n  Expiring within 30 days (renew soon):\n");
    for (i = 0; i < patientCount; i++) {
        Patient *p = &patients[i];
        long left;
        if (strcmp(p->insuranceExpiry, "-") == 0) continue;
        left = dateDiffDays(p->insuranceExpiry, today);
        if (left >= 0 && left <= 30) {
            printf("  ID %-4d %-24.24s %-16.16s expires %s (in %ld day(s))\n",
                   p->id, p->name, p->policyNumber, p->insuranceExpiry, left);
            expiring++;
        }
    }
    if (expiring == 0) printf("  None.\n");
}

static void claimSummaryReport(void)
{
    int i;
    int pending = 0, approved = 0, rejected = 0;
    double pendingAmt = 0.0, approvedAmt = 0.0, claimedAmt = 0.0;

    printf("\n--- Insurance Claim Summary ---\n");
    for (i = 0; i < claimCount; i++) {
        Claim *c = &claims[i];
        claimedAmt += c->amountClaimed;
        if (strcmp(c->status, CL_PENDING) == 0) {
            pending++;
            pendingAmt += c->amountClaimed;
        } else if (strcmp(c->status, CL_APPROVED) == 0) {
            approved++;
            approvedAmt += c->amountApproved;
        } else if (strcmp(c->status, CL_REJECTED) == 0) {
            rejected++;
        }
    }
    printf("  Total claims        : %d\n", claimCount);
    printf("  Pending             : %d  (Rs. %.2f claimed, awaiting decision)\n",
           pending, pendingAmt);
    printf("  Approved            : %d  (Rs. %.2f approved)\n", approved, approvedAmt);
    printf("  Rejected            : %d\n", rejected);
    printf("  Total claimed amount: Rs. %.2f\n", claimedAmt);
}

static void reportsMenu(void)
{
    int choice;

    for (;;) {
        clearScreen();
        printf("============================================================\n");
        printf("  REPORTS\n");
        printf("============================================================\n");
        printf("  1. Daily summary (appointments by status & department)\n");
        printf("  2. Insurance expiry report (expired / expiring soon)\n");
        printf("  3. Claim summary (pending / approved / rejected)\n");
        printf("  0. Back to main menu\n");
        choice = readIntRange("\nSelect option: ", 0, 3);
        if (choice == 0) return;

        switch (choice) {
            case 1: dailyReport(); break;
            case 2: insuranceExpiryReport(); break;
            case 3: claimSummaryReport(); break;
        }
        pauseScreen();
    }
}

/* ------------------------------------------------------------------ */
/* Main menu                                                          */
/* ------------------------------------------------------------------ */

int main(void)
{
    int choice;
    char today[11];

    loadPatients();
    loadAppointments();
    loadClaims();

    /* Make sure the data files exist from the very first run. */
    savePatients();
    saveAppointments();
    saveClaims();

    todayStr(today, sizeof today);

    for (;;) {
        clearScreen();
        printf("============================================================\n");
        printf("  GOVERNMENT HOSPITAL\n");
        printf("  Insurance Patient & Appointment Management System\n");
        printf("  Today: %s   Patients: %d   Appointments: %d   Claims: %d\n",
               today, patientCount, apptCount, claimCount);
        printf("============================================================\n");
        printf("  Register once, book ticket up to 30 days ahead,\n");
        printf("  and skip the daily ticket queue.\n");
        printf("------------------------------------------------------------\n");
        printf("  1. Patient Management\n");
        printf("  2. Appointments / Tickets\n");
        printf("  3. Insurance Claims\n");
        printf("  4. Reports\n");
        printf("  0. Exit\n");
        choice = readIntRange("\nSelect option: ", 0, 4);

        switch (choice) {
            case 1: patientMenu(); break;
            case 2: appointmentMenu(); break;
            case 3: insuranceMenu(); break;
            case 4: reportsMenu(); break;
            case 0:
                savePatients();
                saveAppointments();
                saveClaims();
                printf("\nThank you. Data saved in %s, %s and %s.\n",
                       PATIENTS_FILE, APPOINTMENTS_FILE, CLAIMS_FILE);
                return 0;
        }
    }
}
