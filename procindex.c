#include <stdio.h>
#include <stdlib.h>
#include <dirent.h>
#include <ctype.h>
#include <limits.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <stdbool.h>

#define TABLE_SIZE 273
#define HEAP_CAP 2000

// Bit flags for observations
#define ROOT_OWNED  (1u << 0)
#define HIGH_RSS    (1u << 1)
#define HIGH_THREAD (1u << 2)

// Thresholds for Bit flags
#define RSS_THRESHOLD 70000
#define THREAD_THRESHOLD 5

int all_digits(const char text[]);
struct Process *create_process(long pid, long ppid, const char name[], const char state, int userID, int threads, long vmrss, struct Process **root, struct Process **tail);

// Process Info
struct Process {
    long pid;
    long ppid;
    char name[64];
    char state;
    int userID;
    int threads;
    long vmrss;
    
    struct Process *next;
    struct Process *hash_next;
    unsigned int flags;
};



// Hash Table for processes by PID
struct ProcTable {
    struct Process *buckets[TABLE_SIZE];
};

// Max Heap ordered by VmRSS
struct RssHeap {
    struct Process **heap;
    int size;
    int capacity;
};

int hash_pid(int pid) {
    return pid % TABLE_SIZE;
}

void free_linked_list(struct Process **root) {
    if (root == NULL) return;

    struct Process *cur = *root;
    while (cur != NULL) {
        struct Process *temp = cur->next;
        free(cur);
        cur = temp;
    }
    *root = NULL;
}

// Hash process and throw into a bucket
int hash_insert(struct ProcTable *table, struct Process *proc) {
    if (table == NULL || proc == NULL) return 0;

    int bucket = hash_pid(proc->pid);

    if ((table->buckets)[bucket] == NULL) {
        (table->buckets)[bucket] = proc;
        return 1;
    }

    struct Process *current = (table->buckets)[bucket];
    while (current->hash_next != NULL) {
        current = current->hash_next;
    }
    current->hash_next = proc;
    return 1;
}

struct Process *find_proc(struct ProcTable *table, long pid) {
    if (table == NULL) return NULL;
    int bucket = hash_pid(pid);

    if ((table->buckets)[bucket] == NULL) return NULL;

    struct Process *cur = (table->buckets)[bucket];
    while(cur != NULL) {
        if (cur->pid == pid) return cur;
        cur = cur->hash_next;
    }

    return NULL;
}

// Testing Function
void print_table(struct ProcTable *table) {
    for (int i=0; i < TABLE_SIZE; i++) {
        printf("%d: ", i);
        struct Process *current = (table->buckets)[i];
        while (current != NULL) {
            printf("%ld ", current->pid);
            current = current->hash_next;
        }
        printf("\n");
    }
}

//Testing Linked List
void print_linked_list(struct Process *root) {
    if (root == NULL) return;

    struct Process *current = root;
    while(current != NULL) {
        printf("%ld -> ", current->pid);
        current = current->next;
    }
    printf("\n");
}

//Heap functions
int heap_insert(struct RssHeap *heap, struct Process *proc) {
    if (heap == NULL || proc == NULL) return 0;
    if (heap->size >= heap->capacity) return 0;
    
    (heap->heap)[(heap->size)++] = proc;
    int rss = proc->vmrss;
    
    // parent index
    int pos = (heap->size)-1;
    int p_i = (pos-1) / 2;
    while (pos > 0) {
        if (rss <= (heap->heap)[p_i]->vmrss) {
            break;
        }
        (heap->heap)[pos] = (heap->heap)[p_i];
        (heap->heap)[p_i] = proc;
        pos = p_i;
        p_i = (pos-1) / 2;
    }

    return 1;
}

struct Process *heap_pop(struct RssHeap *heap) {
    if (heap == NULL || heap->size == 0) return NULL;

    struct Process *root_proc = (heap->heap)[0];
    struct Process *top_proc = (heap->heap)[(heap->size)-1];
    (heap->heap)[0] = top_proc;
    (heap->heap)[(heap->size)-1] = NULL;
    (heap->size)--;

    long rss_val = top_proc->vmrss;
    int pos = 0;
    int left = 2*pos + 1;
    int right = 2*pos + 2;
    while (left < (heap->size)) {
        if ((right >= (heap->size) && (heap->heap)[left]->vmrss <= rss_val)) {
            break;
        }
        if (right < (heap->size) && (heap->heap)[left]->vmrss <= rss_val && (heap->heap)[right]->vmrss <= rss_val) {
            break;
        }
        if (right >= (heap->size) && (heap->heap)[left]->vmrss > rss_val) {
            (heap->heap)[pos] = (heap->heap)[left];
            (heap->heap)[left] = top_proc;
            pos = left;
            left = 2*pos + 1;
            right = 2*pos + 2;
        }
        else if ((heap->heap)[left]->vmrss > (heap->heap)[right]->vmrss) {
            (heap->heap)[pos] = (heap->heap)[left];
            (heap->heap)[left] = top_proc;
            pos = left;
            left = 2*pos + 1;
            right = 2*pos + 2;  
        }
        else if ((heap->heap)[right]->vmrss > rss_val ) {
            (heap->heap)[pos] = (heap->heap)[right];
            (heap->heap)[right] = top_proc;
            pos = right;
            left = 2*pos + 1;
            right = 2*pos + 2;
        }
    }


    return root_proc;
}

// O(n log n)
void copy_heap(struct RssHeap *old_heap, struct RssHeap *new_heap) {
    if (old_heap == NULL || new_heap == NULL) return;
    for (int i=0; i < (old_heap->size); i++) {
        heap_insert(new_heap, (old_heap->heap)[i]);
    }
}

//Testing Heap
void print_heap(struct RssHeap *heap) {
    if (heap == NULL) return;
    for (int i=0; i < (heap->size); i++) {
        printf("Index: [%d], PID: %ld, VmRSS: %ld\n", i, (heap->heap)[i]->pid, (heap->heap)[i]->vmrss);
    }
}

// next string after an index, helper function
int next_str(const char text[], char new_str[], size_t start, size_t buffer) {
    if (buffer == 0) return 0;
    size_t length = strlen(text);

    new_str[0] = '\0';

    while (start < length && (text[start] == ' ' || text[start] == '\t' || text[start] == '\n')) {
        start++;
    }

    if (start >= length) {
        return 0;
    }

    size_t j=0;
    for (size_t i = start; text[i] != '\0' && text[i] != ' ' && text[i] != '\t' && text[i] != '\n'; i++) {
        if (j >= buffer - 1) {
            new_str[0] = '\0';
            return 0;
        }

        new_str[j++] = text[i];
    }

    new_str[j] = '\0';

    return 1;
}

struct Process *build_process(long pid, struct Process **root, struct Process **tail) {
    char status_path[256];

    long ppid;
    char name[64];
    char state;
    int userID;
    int threads;
    long vmrss = -1;

    bool ppid_read = false, name_read = false, state_read = false, userID_read = false, threads_read = false;

    snprintf(status_path, sizeof(status_path), "/proc/%ld/status", pid);
    
    FILE *status_file = fopen(status_path, "r");

    if (status_file == NULL) {
        perror("Process status");
        return NULL;
    }

    char line[512];

    while (fgets(line, sizeof(line), status_file) != NULL) {
        if (strncmp(line, "Name:", 5) == 0) {
            if (!next_str(line, name, 5, sizeof(name))) {
                fclose(status_file);
                return NULL;
            }
            name_read = true;
        }
        else if (strncmp(line, "State:", 6) == 0) {
            char temp[2];
            if (!next_str(line, temp, 6, sizeof(temp))) {
                fclose(status_file);
                return NULL;
            }
            state = temp[0];
            state_read = true;
        }
        else if (strncmp(line, "PPid:", 5) == 0) {
            char temp[64];
            if (!next_str(line, temp, 5, sizeof(temp))) {
                fclose(status_file);
                return NULL;
            }
            errno = 0;
            char *end;
            ppid = strtol(temp, &end, 10);
            if (errno == ERANGE || !all_digits(temp) || ppid < 0 || *end != '\0' || ppid > INT_MAX) {
                fclose(status_file);
                return NULL;
            }
            ppid_read = true;
        }
        else if (strncmp(line, "Uid:", 4) == 0) {
            char temp[64];
            if (!next_str(line, temp, 4, sizeof(temp))) {
                fclose(status_file);
                return NULL;
            }
            errno = 0;
            char *end;

            long val = strtol(temp, &end, 10);
            if (errno == ERANGE || !all_digits(temp) || val < 0 || *end != '\0' || val > INT_MAX) {
                fclose(status_file);
                return NULL;
            }
            userID = val;
            userID_read = true;
        }
        else if (strncmp(line, "VmRSS:", 6) == 0) {
            char temp[64];
            if (!next_str(line, temp, 6, sizeof(temp))) {
                continue;
            }
            errno = 0;
            char *end;
            vmrss = strtol(temp, &end, 10);
            if (errno == ERANGE || !all_digits(temp) || vmrss < 0 || *end != '\0') {
                fclose(status_file);
                return NULL;
            }
        }
        else if (strncmp(line, "Threads:", 8) == 0) {
            char temp[64];
            if (!next_str(line, temp, 8, sizeof(temp))) {
                fclose(status_file);
                return NULL;
            }
            errno = 0;
            char *end;
            long val = strtol(temp, &end, 10);
            if (errno == ERANGE || !all_digits(temp) || val <= 0 || *end != '\0' || val > INT_MAX) {
                fclose(status_file);
                return NULL;
            }
            threads = val;
            threads_read = true;
        }
    }

    fclose(status_file);

    if (!(ppid_read && name_read && state_read && userID_read && threads_read)) return NULL;

    return create_process(pid, ppid, name, state, userID, threads, vmrss, root, tail);
}

// Helper for read_process, creates process
struct Process *create_process(long pid, long ppid, const char name[], const char state, int userID, int threads, long vmrss, struct Process **root, struct Process **tail) {
    if (pid <= 0 || ppid < 0 || name[0] == '\0' || state == '\0' || userID < 0 || threads <= 0 || vmrss < -1) return NULL;

    struct Process *proc = malloc(sizeof(*proc));

    if (proc == NULL) return NULL;

    proc->pid = pid;
    proc->ppid = ppid;
    snprintf(proc->name, sizeof(proc->name), "%s", name);

    proc->state = state;
    proc->userID = userID;
    proc->threads = threads;
    proc->vmrss = vmrss;

    // Linked list insertion
    if (*root == NULL) {
        *root = proc;
    }
    else {
        (*tail)->next = proc;
    }
    *tail = proc;

    proc->next = NULL;
    proc->hash_next = NULL;

    unsigned int flags = 00;
    
    if (userID == 0) {
        flags |= ROOT_OWNED;
    }
    if (vmrss >= RSS_THRESHOLD) {
        flags |= HIGH_RSS;
    }
    if (threads >= THREAD_THRESHOLD) {
        flags |= HIGH_THREAD;
    }

    proc->flags = flags;

    return proc;
}

int log_processes(struct RssHeap *heap, struct ProcTable *proc_table, struct Process **root, struct Process **tail) {
    if (heap == NULL || proc_table == NULL || root == NULL || tail == NULL) return 0;
    DIR *dir = opendir("/proc");

    if (dir == NULL) {
        perror("Opening /proc");
        *root = NULL;
        return 0;
    }

    struct dirent *entry;
    size_t process_count = 0;

    while ((entry = readdir(dir)) != NULL) {
        char *end;

        long pid = strtol(entry->d_name, &end, 10);
        if (all_digits(entry->d_name) && pid > 0 && *end == '\0' && pid <= INT_MAX) {
            struct Process *proc = build_process(pid, root, tail);
            
            if (proc == NULL) {
                continue;
            }

            process_count++;
        }
    }
    closedir(dir);
    
    if (process_count == 0) return 0;
    heap->heap = malloc(process_count * sizeof(struct Process *));
    if ((heap->heap) == NULL) return 0;

    heap->size = 0;
    heap->capacity = process_count;

    struct Process *cur = *root;
    while (cur != NULL) {
        if (!heap_insert(heap, cur)) {
            free(heap->heap);
            heap->heap = NULL;
            heap->size = 0;
            heap->capacity = 0;
            return 0;
        }
        hash_insert(proc_table, cur);
        cur = cur->next;
    }

    return 1;
}

void output_summary(struct Process *root) {
    printf("ProcIndex Snapshot\n\n");

    if (root == NULL) {
        printf("Error retreiving process list.\n");
        return;
    }

    int proc_num = 0, root_owned = 0, sleeping = 0, running = 0, total_threads = 0;
    long total_rss = 0;
    int high_rss_num = 0, high_thread_num = 0;

    struct Process *current = root;
    while (current != NULL) {
        proc_num++;
        if (current->flags & ROOT_OWNED) root_owned++;
        if (current->state == 'S') sleeping++;
        else if (current->state == 'R') running++;
        total_threads += current->threads;
        if (current->vmrss > 0) total_rss += current->vmrss;
        if (current->flags & HIGH_RSS) high_rss_num++;
        if (current->flags & HIGH_THREAD) high_thread_num++;
        current = current->next;
    }

    printf("Processes indexed: %d\n", proc_num);
    printf("Root-owned: %d\n", root_owned);
    printf("Sleeping: %d\n", sleeping);
    printf("Running: %d\n", running);
    printf("Total Threads: %d\n", total_threads);
    printf("Total resident memory: %ld KiB\n", total_rss);
    printf("High-RSS flagged: %d\n", high_rss_num);
    printf("Many-thread flagged: %d\n", high_thread_num);
}

void find_pid_output(struct ProcTable *table, long pid) {
    struct Process *proc = find_proc(table, pid);
    if (proc == NULL) {
        printf("Process %ld not found.\n", pid);
        return;
    }

    printf("PID: %ld\n", proc->pid);
    printf("PPID: %ld\n", proc->ppid);
    printf("Name: %s\n", proc->name);
    printf("State: %c\n", proc->state);
    printf("User ID: %d\n", proc->userID);
    printf("Threads: %d\n", proc->threads);
    printf("VmRSS: ");
    if (proc->vmrss <= 0) printf("Unavailable.\n");
    else printf("%ld KiB\n", proc->vmrss);
    printf("Flags:\n");
    if (proc->flags & ROOT_OWNED) printf("Root owned.\n");
    if (proc->flags & HIGH_RSS) printf("High VmRSS.\n");
    if (proc->flags & HIGH_THREAD) printf("High Number of Threads.\n");
}

// Pop root each time and take new one
void print_top(struct RssHeap *heap, int n) {

    for(int i=0; i < n; i++) {
        struct Process *proc = heap_pop(heap);
        if (proc == NULL) break;;
        printf("%d. PID %ld\t%s", i+1, proc->pid, proc->name);
        if (proc->vmrss < 0) {
            printf("\t\tVmRSS Unavailable.\n");
        }
        else if (strlen(proc->name) < 8) {
            printf("\t\t\t%ld KiB\t\n", proc->vmrss);
        }
        else {
            printf("\t\t%ld KiB\t\n", proc->vmrss);
        }
    }

}

void print_children(struct Process *root, long ppid) {
    if (ppid < 0) return;

    printf("Children of Process %ld:\n", ppid);
    int total = 0;
    struct Process *cur = root;
    while (cur != NULL) {
        if (cur->ppid == ppid) {
            printf("%d. PID: %ld\t%s\n", ++total, cur->pid, cur->name);
        }
        cur = cur->next;
    }

    if (total == 0) {
        printf("No child processes found.\n");
    }
    else {
        printf("Total child processes: %d\n", total);
    }

}

void invalid_arg_msg(void) {
    printf("Usage:\n");
    printf("./procindex summary\n");
    printf("./procindex find <PID>\n");
    printf("./procindex top <N>\n");
    printf("./procindex children <PID>\n");
}

void free_all(struct Process **root, struct ProcTable **table, struct RssHeap **rssheap) {
    free_linked_list(root);
    free((*rssheap)->heap);
    free(*rssheap);
    *rssheap = NULL;
    free(*table);
    *table = NULL;
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        invalid_arg_msg();
        return 1;
    }

    struct ProcTable *table = malloc(sizeof(*table));
    if (table == NULL) return 2;
    *table = (struct ProcTable){0};

    struct RssHeap *rss_heap = malloc(sizeof(*rss_heap));
    if (rss_heap == NULL) {
        free(table);
        return 2;
    }
    *rss_heap = (struct RssHeap){0};

    struct Process *root = NULL;
    struct Process *tail = NULL;

    if (!log_processes(rss_heap, table, &root, &tail)) {
        free_all(&root, &table, &rss_heap);
        return 3;
    }

    if (argc == 2 && strcmp(argv[1], "summary") == 0) {
        output_summary(root);
    }

    else if (strcmp(argv[1], "find") == 0) {
        if (argc != 3) {
            invalid_arg_msg();
            free_all(&root, &table, &rss_heap);
            return 1;
        }
        errno = 0;
        char *end;
        long pid = strtol(argv[2], &end, 10);
        if (all_digits(argv[2]) && pid >= 0 && *end == '\0' && errno != ERANGE && pid <= INT_MAX) {
            find_pid_output(table, pid);
        }
        else {
            invalid_arg_msg();
            free_all(&root, &table, &rss_heap);
            return 1;
        }
    }

    else if (strcmp(argv[1], "top") == 0) {
        if (argc != 3) {
            invalid_arg_msg();
            free_all(&root, &table, &rss_heap);
            return 1;
        }
        errno = 0;
        char *end;
        long val = strtol(argv[2], &end, 10);
        if (all_digits(argv[2]) && val > 0 && *end == '\0' && errno != ERANGE && val <= INT_MAX) {
            print_top(rss_heap, val);
        }
        else {
            invalid_arg_msg();
            free_all(&root, &table, &rss_heap);
            return 1;
        }
    }

    else if (strcmp(argv[1], "children") == 0) {
        if (argc != 3) {
            invalid_arg_msg();
            free_all(&root, &table, &rss_heap);
            return 1;
        }
        char *end;
        long pid = strtol(argv[2], &end, 10);
        if (all_digits(argv[2]) && pid >= 0 && *end == '\0') {
            print_children(root, pid);
        }
        else {
            invalid_arg_msg();
            free_all(&root, &table, &rss_heap);
            return 1;
        }
    }

    else {
        invalid_arg_msg();
        free_all(&root, &table, &rss_heap);
        return 1;
    }

    free_all(&root, &table, &rss_heap);

    return 0;
}





int all_digits(const char text[]) {
    if (text[0] == '\0') return 0;

    for (size_t i=0; text[i] != '\0'; i++) {
        if (!isdigit((unsigned char)text[i])) {
            return 0;
        }
    }
    return 1;
}